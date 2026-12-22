// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Live: what the viewers see, the scenes, the places it goes to, and what a streamer needs at hand while playing.

import { button, el } from '../dom.js';
import { icon } from '../menu.js';
import { big, clock, face, group, long, reicon, rows, say, sure, toggle } from './parts.js';

const SIGNS = new Set(['twitch', 'youtube', 'tiktok']);

/** The sign of a place's platform, or a transmitter for an address of one's own. */
export function sign(platform, size = 26) {
  if (!SIGNS.has(platform)) return icon('broadcast', size);
  const i = el('img');
  i.src = `../img/platforms/from-${platform}.svg`;
  i.alt = '';
  i.width = size;
  i.height = size;
  return i;
}

/** This player streams, or has all it takes: the desktop app lists its places also without a key, for the scenes in OBS. */
export function streams(app) {
  const l = app.get('live');
  return !!l && l.ready !== false;
}

/** One picture of the stream: what is on it now, and which one it is. */
function shot(words, cls) {
  const root = el('div', `c-shot ${cls}`);
  const picture = el('img');
  picture.alt = '';
  const label = el('span', 'c-onair', words);
  root.append(picture, label);
  return {
    root,
    label,
    set(data) {
      picture.hidden = !data;
      if (data && picture.src !== data) picture.src = data;
    },
  };
}

/** Somebody wants in, or whose turn it is: the two things that must not be missed while playing. */
export function doors(app) {
  const root = el('div', 'c-doors');
  const waiting = el('div', 'c-waiting');
  const turn = el('div', 'c-card c-turn');
  const words = el('span', 'c-words');
  const who = el('b');
  const then = el('small');
  words.append(who, then);
  const next = button('c-button', 'Next', () => app.do('next-turn'));
  turn.append(icon('clock', 22), words, next);
  root.append(waiting, turn);

  return {
    root,
    draw() {
      const room = app.get('room');
      rows(waiting, room && app.can('admit') ? room.waiting || [] : [], (w) => w.id, (w) => {
        const card = el('div', 'c-card c-knock');
        const text = el('span', 'c-words');
        const name = el('b');
        text.append(name, el('small', '', w.web ? 'With a browser' : 'With the app'));
        const no = button('c-button icon', '', () => app.do('admit', { id: w.id, allow: false }));
        no.append(icon('close', 18));
        no.setAttribute('aria-label', `${w.name} may not join`);
        card.append(face(w.name), text, no, button('c-button go', 'Let in', () => app.do('admit', { id: w.id, allow: true }, `${w.name} may join`)));
        return { root: card, name };
      }, (row, w) => say(row.name, `${w.name} wants to join`));
      const c = room && room.control;
      const turns = c && c.policy === 'turns' && c.holder !== null;
      turn.hidden = !turns;
      if (turns) {
        const named = (slot) => ((room.players || []).find((p) => p.slot === slot) || {}).name || 'Nobody';
        this.left = c.leftSeconds === null ? null : c.leftSeconds * 1000;
        this.paused = c.paused;
        // Whoever looks at their own turn is "You"
        this.who = c.holder === room.me ? 'You play' : `${named(c.holder)} plays`;
        turn.classList.toggle('mine', c.holder === room.me);
        say(then, c.next === null ? '' : c.next === room.me ? 'Then you' : `Then ${named(c.next)}`);
        next.hidden = !app.can('next-turn');
        this.tick();
      }
      root.hidden = turn.hidden && !waiting.childElementCount;
    },
    tick() {
      if (turn.hidden || !this.who) return;
      const left = this.left === null ? '' : this.paused ? ' · paused' : ` · ${clock(this.left - app.age('room'))} left`;
      say(who, `${this.who}${left}`);
    },
  };
}

/** The scenes, with a small picture of each. */
export function scenes(app) {
  const root = el('div', 'c-scenes');
  return {
    root,
    draw() {
      const live = app.get('live') || {};
      rows(root, live.scenes || [], (s) => s.id, (s) => {
        const b = button('c-scene', '', () => app.do('scene', { id: s.id }, `${s.name} is on air`));
        const picture = el('img');
        picture.alt = '';
        const name = el('b');
        b.append(picture, name);
        return { root: b, picture, name };
      }, (row, s) => {
        const data = app.get(`scene.${s.id}`);
        row.picture.hidden = !data;
        if (data && row.picture.src !== data) row.picture.src = data;
        say(row.name, s.name);
        row.root.setAttribute('aria-pressed', s.id === live.scene ? 'true' : 'false');
        row.root.disabled = !app.can('scene');
      });
    },
  };
}

function placeWords(p) {
  if (p.problem) return p.problem;
  if (p.state === 'live') return p.viewers === undefined || p.viewers === null ? 'Live' : `${p.viewers} watching`;
  if (p.state === 'starting') return 'Connecting';
  if (p.state === 'again') return 'Connecting again';
  return p.on ? 'Ready' : 'Off';
}

export const live = {
  id: 'live',
  name: 'Live',
  icon: 'broadcast',
  parts: ['live', 'room', 'session', 'clips', 'queue', 'alerts', 'shot.wide', 'shot.upright', 'scene.'],
  sees: ['shots', 'scenes'],
  shown: (app) => !!app.get('live'),

  make(app) {
    const root = el('div', 'c-page c-live');
    const wide = shot('On air', 'wide');
    const upright = shot('Upright', 'upright');
    const shots = el('div', 'c-shots');
    shots.append(wide.root, upright.root);

    const all = group('Scenes', '');
    const tiles = scenes(app);
    all.root.append(tiles.root);
    const again = button('c-button small', 'Countdown again', () => app.do('countdown', {}, 'The countdown starts again'));
    all.head.append(again);

    const places = group('Live', '');
    const grid = el('div', 'c-places');
    places.root.append(grid);
    const start = big('broadcast', 'Go live', () => app.do('live-start', {}, 'Going live'), 'go');
    const stop = big('broadcast', 'Stop the stream', null, 'bad');
    sure(stop, stop.words, 'Really stop?', () => app.do('live-stop', {}, 'The stream has ended'));
    const startStop = el('div', 'c-row');
    startStop.append(start, stop);
    places.root.append(startStop);

    const quick = el('div', 'c-quick');
    const clip = big('clip', 'Save clip', () => app.do('clip', {}, 'Clip saved'), 'go');
    const mic = big('mic', 'Mic on', () => app.flipMic());
    const round = big('check', 'Round over', () => app.do('round-over', {}, 'Round over'));
    const skip = big('skip', 'Skip alert', () => app.do('alert-skip'));
    quick.append(clip, mic, round, skip);

    const door = doors(app);
    root.append(shots, all.root, door.root, quick, places.root);

    const onAir = () => {
      const l = app.get('live') || {};
      say(places.sub, l.on ? long((l.seconds || 0) + app.age('live') / 1000) : 'Not live');
    };
    return {
      root,
      draw() {
        const l = app.get('live');
        if (!l) return;
        const now = (l.scenes || []).find((s) => s.id === l.scene);
        say(wide.label, `${l.on ? 'On air' : 'Preview'} · ${now ? now.name : ''}`);
        wide.root.classList.toggle('on', !!l.on);
        wide.set(app.get('shot.wide'));
        upright.set(app.get('shot.upright'));
        // On a phone there is no preview before it goes out: no empty box then
        upright.root.hidden = !l.upright || (!l.on && !app.get('shot.upright'));
        wide.root.hidden = l.wide === false || (!l.on && !app.get('shot.wide'));
        shots.hidden = upright.root.hidden && wide.root.hidden;
        all.root.hidden = !l.on && !app.can('scene');
        shots.classList.toggle('both', !upright.root.hidden && !wide.root.hidden);
        say(all.sub, l.upright && l.wide !== false ? 'Wide and upright switch together' : '');
        tiles.draw();
        again.hidden = !app.can('countdown') || l.scene !== 'starting';

        rows(grid, l.places || [], (p) => p.id, (p) => {
          const t = toggle('', '', (on) => app.do('place', { id: p.id, on }));
          t.root.prepend(sign(p.platform));
          return t;
        }, (t, p) => {
          say(t.title, p.name);
          say(t.sub, placeWords(p));
          t.root.classList.toggle('bad', !!p.problem);
          t.set(!!p.on);
          t.root.disabled = !app.can('place');
        });
        start.hidden = !!l.on || !app.can('live-start');
        start.disabled = !(l.places || []).some((p) => p.on);
        stop.hidden = !l.on || !app.can('live-stop');
        startStop.hidden = start.hidden && stop.hidden;
        onAir();

        const clips = app.get('clips');
        clip.hidden = !app.can('clip') || !clips || !clips.wanted;
        const session = app.get('session');
        mic.hidden = !app.can('mic') || !session || !session.mic;
        if (!mic.hidden) {
          say(mic.words, session.mic.on ? 'Mic on' : 'Mic off');
          reicon(mic, session.mic.on ? 'mic' : 'mic-off');
          mic.classList.toggle('off', !session.mic.on);
        }
        const queue = app.get('queue');
        round.hidden = !app.can('round-over') || !queue || !queue.on;
        const alerts = app.get('alerts');
        skip.hidden = !app.can('alert-skip') || !alerts || !alerts.now;
        door.draw();
      },
      tick() {
        onAir();
        door.tick();
      },
    };
  },
};
