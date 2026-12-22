// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Room: who is here and who plays, who may come in, and how everybody plays. The same as the stream menu's Players.

import { button, el } from '../dom.js';
import { icon } from '../menu.js';
import { choices, face, group, rows, say, sure, toggle } from './parts.js';
import { doors } from './live.js';

const MODES = [['together', 'Together', 'Every controller at once'], ['one-at-a-time', 'One at a time', 'One plays, the others watch'],
  ['only-me', 'Only the host', 'Friends watch'], ['each-their-own', 'Each their own', 'Player 1, 2, 3 and 4']];
const JOIN = [['ask', 'Ask me first', 'You say yes to everybody'], ['watch-first', 'Come in and watch', 'You say who plays'], ['open', 'Come in and play', 'Nobody waits']];
const POLICIES = [['pick-up', 'Whoever picks it up', ''], ['host-decides', 'I hand it on', ''], ['turns', 'Turns with a clock', '']];

/** One line about a player: what they do, and how they are here. */
export function about(p, room) {
  const c = room.control || {};
  const you = p.slot === room.me ? 'You · ' : '';
  if (p.slot === c.holder && room.mode === 'one-at-a-time') return you ? `${you}plays now` : 'Plays now';
  if (p.slot === c.next && c.policy === 'turns') return you ? `${you}plays next` : 'Plays next';
  if (you) return p.host ? 'You · host' : p.canPlay === false ? 'You · only watches' : 'You';
  const how = p.host ? 'Host' : p.web ? 'Browser' : 'App';
  const far = p.rttMs ? ` · ${p.rttMs} ms` : '';
  return `${how}${far}${p.canPlay === false && !p.host ? ' · only watches' : ''}`;
}

/** What can be done with one player, opened by a press on them. */
function person(app, p) {
  const root = el('div', 'c-person');
  const head = button('c-person-head', '');
  const words = el('span', 'c-words');
  const name = el('b');
  const sub = el('small');
  words.append(name, sub);
  const mic = el('span', 'c-mark');
  head.append(face(p.name), words, mic);
  head.setAttribute('aria-expanded', 'false');
  const more = el('div', 'c-person-more');
  more.hidden = true;
  head.addEventListener('click', () => {
    more.hidden = !more.hidden || !more.childElementCount;
    head.setAttribute('aria-expanded', more.hidden ? 'false' : 'true');
  });

  const give = button('c-button', 'Give the controller', () => app.do('give', { slot: p.slot }, `${p.name} plays now`));
  const play = toggle('May play', 'Off: only watches', (on) => app.do('can-play', { slot: p.slot, allowed: on }));
  const silenced = toggle('Microphone', 'Off: nobody hears them', (on) => app.do('silence', { slot: p.slot, on: !on }));
  const cam = toggle('Webcam', 'Off: nobody sees them', (on) => app.do('cam-block', { slot: p.slot, on: !on }));
  const heard = toggle('I hear them', 'Off: silent for you, the others still hear them', (on) => app.do('hear', { slot: p.slot, on }));
  const kick = button('c-button', '');
  const kickWords = el('span', '', 'Remove');
  kick.append(kickWords);
  sure(kick, kickWords, 'Remove now?', () => app.do('kick', { slot: p.slot }, `${p.name} was removed`));
  const block = button('c-button bad', '');
  const blockWords = el('span', '', 'Block');
  block.append(blockWords);
  sure(block, blockWords, 'Block for good?', () => app.do('kick', { slot: p.slot, block: true }, `${p.name} is blocked`));
  const out = el('div', 'c-row');
  out.append(kick, block);
  const parts = [give, play.root, silenced.root, cam.root, heard.root, out];
  root.append(head, more);

  return {
    root,
    update(q, room) {
      say(name, q.name);
      say(sub, about(q, room));
      root.classList.toggle('plays', !!q.inControl && room.mode === 'one-at-a-time');
      const state = q.silenced ? 'mic-off' : q.voice ? 'mic' : '';
      if (mic.dataset.icon !== state) {
        mic.dataset.icon = state;
        mic.replaceChildren(...(state ? [icon(state, 18)] : []));
      }
      const me = q.slot === room.me;
      give.hidden = !app.can('give') || q.canPlay === false || !!q.inControl || room.mode !== 'one-at-a-time';
      play.root.hidden = !app.can('can-play') || q.host;
      silenced.root.hidden = !app.can('silence') || q.host;
      cam.root.hidden = !app.can('cam-block') || q.host;
      heard.root.hidden = !app.can('hear') || me;
      out.hidden = !app.can('kick') || q.host;
      play.set(q.canPlay !== false);
      silenced.set(!q.silenced);
      cam.set(!q.camBlocked);
      heard.set(!q.mutedHere);
      // What does not apply to this one is not in the opened part at all
      const wanted = parts.filter((e) => !e.hidden);
      if (wanted.length !== more.childElementCount || wanted.some((e, i) => more.children[i] !== e)) more.replaceChildren(...wanted);
      if (!wanted.length) more.hidden = true;
      head.disabled = !wanted.length;
    },
  };
}

export function people(app) {
  const root = el('div', 'c-people');
  return {
    root,
    draw() {
      const room = app.get('room') || {};
      rows(root, room.players || [], (p) => `${p.slot}:${p.name}`, (p) => person(app, p), (row, p) => row.update(p, room));
    },
  };
}

export const room = {
  id: 'room',
  name: 'Room',
  icon: 'people',
  parts: ['room', 'app'],
  shown: (app) => !!app.get('room'),
  /** Somebody waits at the door: a mark on the page's sign. */
  count: (app) => (app.can('admit') ? ((app.get('room') || {}).waiting || []).length : 0),

  make(app) {
    const root = el('div', 'c-page c-columns');
    const door = doors(app);
    const left = el('div', 'c-column');
    const right = el('div', 'c-column');

    const here = group('In the room', '');
    const who = people(app);
    here.root.append(who.root);

    const turns = group('Turns', '');
    const pause = button('c-button', 'Pause the clock', () => app.do('pause-turns', { paused: !(app.get('room').control || {}).paused }));
    const longer = button('c-button', '2 minutes more', () => app.do('extend-turn', { minutes: 2 }));
    const clockRow = el('div', 'c-row');
    clockRow.append(pause, longer);
    const policy = choices('Who gets the controller', POLICIES, (v) => app.do('control', { policy: v }));
    turns.root.append(policy.root, clockRow);
    left.append(here.root, turns.root);

    const mode = group('How you play', '');
    const modes = choices('How you play', MODES, (v) => app.do('mode', { mode: v }));
    mode.root.append(modes.root);

    const joining = group('Who may come in', '');
    const lock = toggle('Nobody new', 'The invite works again as soon as this is off', (on) => app.do('lock', { locked: on }));
    const join = choices('Who may come in', JOIN, (v) => app.do('join-policy', { policy: v }));
    joining.root.append(join.root, lock.root);

    const invite = group('Invite', '');
    const code = el('p', 'c-code');
    const copy = button('c-button', 'Copy the link', () => {
      const r = app.get('room') || {};
      const link = r.link || '';
      if (navigator.share && app.device.kind !== 'computer') navigator.share({ url: link }).catch(() => {});
      else if (navigator.clipboard) navigator.clipboard.writeText(link).then(() => app.toast('Copied'), () => {});
    });
    invite.root.append(code, copy);
    right.append(joining.root, invite.root, mode.root);
    root.append(door.root, left, right);

    return {
      root,
      draw() {
        const r = app.get('room');
        if (!r) return;
        door.draw();
        who.draw();
        const n = (r.players || []).length;
        say(here.sub, `${n} ${n === 1 ? 'person' : 'people'}${r.maxGuests && app.can('kick') ? ` · room for ${r.maxGuests + 1}` : ''}`);
        const c = r.control || {};
        turns.root.hidden = !app.can('control') || r.mode !== 'one-at-a-time';
        policy.set(c.policy);
        clockRow.hidden = c.policy !== 'turns' || !c.turnSeconds;
        say(pause, c.paused ? 'Clock goes on' : 'Pause the clock');
        mode.root.hidden = !app.can('mode');
        modes.set(r.mode);
        modes.show('each-their-own', !!r.eachTheirOwn || r.mode === 'each-their-own');
        joining.root.hidden = !app.can('join-policy');
        join.set(r.joinPolicy);
        lock.set(!!r.locked);
        invite.root.hidden = !r.link;
        code.hidden = !r.code;
        say(code, r.code || '');
        say(copy, navigator.share && app.device.kind !== 'computer' ? 'Share the invite' : 'Copy the invite');
        copy.disabled = !!r.locked;
        right.hidden = [joining.root, invite.root, mode.root].every((e) => e.hidden);
      },
      tick() { door.tick(); },
    };
  },
};
