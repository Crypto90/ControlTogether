// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The companion's other pages: the viewer queue, overlays and alerts, the look, clips, sound, and the device the game
// runs on. Each shows what the app sent, and nothing the app did not offer.

import { button, el } from '../dom.js';
import { icon } from '../menu.js';
import { big, choices, clock, face, group, groups, loudness, rows, say, sure, toggle } from './parts.js';

const LENGTHS = [[0, 'No clock'], [5, '5 min'], [8, '8 min'], [10, '10 min'], [15, '15 min'], [30, '30 min']];

export const queue = {
  id: 'queue',
  name: 'Queue',
  icon: 'queue',
  parts: ['queue', 'app'],
  shown: (app) => !!app.get('queue'),
  count: (app) => ((app.get('queue') || {}).line || []).length,

  make(app) {
    const root = el('div', 'c-page c-columns');
    const left = el('div', 'c-column');
    const right = el('div', 'c-column');
    const on = toggle('Viewers may join', '', (v) => app.do('queue-on', { on: v }));
    const now = group('Playing now', '');
    const playing = el('div', 'c-people');
    const over = big('check', 'Round over', () => app.do('round-over', {}, 'Round over, the next are called'), 'go');
    const keep = big('refresh', 'One more round', () => app.do('queue-keep', {}, 'The same play on'));
    const buttons = el('div', 'c-row');
    buttons.append(over, keep);
    now.root.append(playing, buttons);
    const line = group('Waiting', '');
    const waiting = el('div', 'c-people');
    const nobody = el('p', 'c-soft', 'Nobody waits.');
    line.root.append(waiting, nobody);
    left.append(on.root, now.root, line.root);

    const rules = group('Rules', '');
    const seats = el('div', 'c-step');
    const seatsN = el('b');
    const step = (by, words) => {
      const b = button('c-button icon', '', () => app.do('queue-set', { seats: (app.get('queue').seats || 1) + by }));
      b.append(icon(by < 0 ? 'minus' : 'plus', 16));
      b.setAttribute('aria-label', words);
      return b;
    };
    const fewer = step(-1, 'Fewer at once');
    const morePlaces = step(1, 'More at once');
    seats.append(el('span', '', 'Viewers at once'), fewer, seatsN, morePlaces);
    const length = choices('How long a round is', LENGTHS, (v) => app.do('queue-set', { turnMinutes: v }));
    length.root.classList.add('low');
    const subs = toggle('Subscribers first', '', (v) => app.do('queue-set', { subscribersFirst: v }));
    const away = toggle('Leave out who is not there', 'Called and did not come: the next one is', (v) => app.do('queue-set', { skipAbsent: v }));
    const twitch = toggle('Only with an account', 'Everybody else reads along', (v) => app.do('queue-set', { twitchOnly: v }));
    const open = toggle('New ones may line up', 'Off: only who waits already', (v) => app.do('queue-set', { open: v }));
    rules.root.append(seats, length.root, subs.root, away.root, twitch.root, open.root);
    const link = group('Its link', 'For the description of the stream');
    const copy = button('c-button', 'Copy the link', () => {
      if (navigator.clipboard) navigator.clipboard.writeText(app.get('queue').link || '').then(() => app.toast('Copied'), () => {});
    });
    link.root.append(copy);
    right.append(rules.root, link.root);
    root.append(left, right);

    const entry = (e) => {
      const card = el('div', 'c-card');
      const words = el('span', 'c-words');
      const name = el('b');
      const sub = el('small');
      words.append(name, sub);
      const out = button('c-button', '');
      const outWords = el('span', '', 'Remove');
      out.append(outWords);
      sure(out, outWords, 'Remove now?', () => app.do('queue-remove', { id: e.id }, `${e.name} is out`));
      card.append(face(e.name), words, out);
      return { root: card, name, sub, out };
    };
    const words = (row, text, e) => {
      say(row.name, e.name);
      say(row.sub, text);
      row.out.hidden = !app.can('queue-remove');
    };
    const tick = () => {
      const q = app.get('queue') || {};
      const left_ms = q.roundLeft ? q.roundLeft - app.age('queue') : 0;
      say(now.sub, q.roundLeft ? `${clock(left_ms)} left` : q.round ? `Round ${q.round}` : '');
    };
    return {
      root,
      draw() {
        const q = app.get('queue');
        if (!q) return;
        on.set(!!q.on);
        on.root.disabled = !app.can('queue-on') || (!q.on && q.allowed === false);
        say(on.sub, q.error || (!q.on && q.why) || (q.on ? `${(q.line || []).length} wait` : 'With !join in the chat, or by the link'));
        now.root.hidden = !q.on;
        line.root.hidden = !q.on;
        rows(playing, q.playing || [], (e) => e.id, entry, (row, e) => words(row, e.away ? 'Not here yet' : 'Plays', e));
        rows(waiting, q.line || [], (e) => e.id, entry, (row, e) => words(row, `${e.place}. in line${e.sub ? ' · subscriber' : ''}${e.ready ? '' : ' · not ready'}`, e));
        nobody.hidden = (q.line || []).length > 0;
        over.hidden = keep.hidden = !app.can('round-over') || !(q.playing || []).length;
        rules.root.hidden = !app.can('queue-set');
        say(seatsN, String(q.seats || 1));
        fewer.disabled = (q.seats || 1) <= 1;
        morePlaces.disabled = (q.seats || 1) >= (q.seatsMost || 1);
        length.set(q.turnMinutes);
        subs.set(!!q.subscribersFirst);
        away.set(!!q.skipAbsent);
        twitch.set(!!q.twitchOnly);
        open.set(q.open !== false);
        link.root.hidden = !q.link;
        tick();
      },
      tick,
    };
  },
};

export const overlays = {
  id: 'overlays',
  name: 'Overlays',
  icon: 'layers',
  parts: ['overlays', 'display', 'alerts', 'app'],
  shown: (app) => !!app.get('overlays') || !!app.get('alerts'),

  make(app) {
    const root = el('div', 'c-page c-columns');
    const left = el('div', 'c-column');
    const right = el('div', 'c-column');
    const shown = group('What is shown', 'Changes at once');
    const lists = el('div', 'c-packs');
    shown.root.append(lists);
    left.append(shown.root);
    // The arrangements kept in the app under Settings › Overlays & OBS
    const display = group('How it is arranged', 'On your own game picture');
    const arranged = el('div');
    display.root.append(arranged);
    let presets = null;
    let madeOf = '';

    const alerts = group('Alerts', '');
    const card = el('div', 'c-card');
    const words = el('span', 'c-words');
    const title = el('b');
    const sub = el('small');
    words.append(title, sub);
    card.append(icon('gift', 22), words);
    const skip = big('skip', 'Skip', () => app.do('alert-skip'));
    const clear = big('trash', 'Clear all', () => app.do('alert-clear', {}, 'No alert waits any more'));
    const line = el('div', 'c-row');
    line.append(skip, clear);
    const hold = toggle('Hold alerts', 'They wait, and come when this is off again', (on) => app.do('alert-pause', { on }));
    const test = group('Try one', 'Shows on the stream');
    const kinds = el('div', 'c-kinds');
    test.root.append(kinds);
    alerts.root.append(card, line, hold.root);
    right.append(alerts.root, test.root, display.root);
    root.append(left, right);

    return {
      root,
      draw() {
        const all = app.get('overlays') || [];
        shown.root.hidden = !all.length;
        const kinds_ = groups(all, (o) => o.group, (o) => o.group);
        rows(lists, kinds_, (g) => g.id, () => {
          const box = el('div');
          const name = el('h3', 'c-sub');
          const list = el('div', 'c-switches');
          box.append(name, list);
          return { root: box, name, list };
        }, (box, g) => {
          say(box.name, g.name);
          box.name.hidden = kinds_.length < 2;
          rows(box.list, g.items, (o) => o.id, (o) => toggle('', '', (on) => app.do('overlay', { id: o.id, on })), (t, o) => {
            say(t.title, o.name);
            const sub_ = o.sub && o.sub !== g.name ? o.sub : '';
            say(t.sub, sub_);
            t.set(!!o.on);
            t.root.disabled = !app.can('overlay');
          });
        });
        const d = app.get('display');
        display.root.hidden = !d || !app.can('display') || !(d.presets || []).length;
        if (!display.root.hidden) {
          const key = JSON.stringify(d.presets);
          if (madeOf !== key) {
            madeOf = key;
            presets = choices('How it is arranged', d.presets.map((name, i) => [i, name]), (i) => app.do('display', { index: i }));
            arranged.replaceChildren(presets.root);
          }
          presets.set(d.now);
        }
        const a = app.get('alerts');
        alerts.root.hidden = test.root.hidden = !a;
        if (!a) return;
        say(title, a.now ? a.now : 'No alert now');
        say(sub, a.waiting ? `${a.waiting} more wait` : '');
        skip.disabled = !a.now;
        clear.disabled = !a.now && !a.waiting;
        line.hidden = !app.can('alert-skip');
        hold.set(!!a.paused);
        hold.root.hidden = !app.can('alert-pause');
        test.root.hidden = !app.can('alert-test');
        rows(kinds, a.kinds || [], (k) => k.id, (k) => ({ root: button('c-button', k.name, () => app.do('alert-test', { kind: k.id })) }), () => {});
      },
    };
  },
};

export const look = {
  id: 'look',
  name: 'Look',
  icon: 'palette',
  parts: ['looks', 'app'],
  shown: (app) => !!app.get('looks'),

  make(app) {
    const root = el('div', 'c-page');
    const all = group('The stream’s look', 'Scenes, alerts and overlays change together, also while live');
    const grid = el('div', 'c-looks');
    all.root.append(grid);
    root.append(all.root);
    return {
      root,
      draw() {
        const l = app.get('looks') || {};
        rows(grid, l.list || [], (x) => x.id, (x) => {
          const b = button('c-look', '', () => app.do('look', { id: x.id }, `${x.name} is on`));
          const picture = el('img');
          picture.alt = '';
          const name = el('b');
          b.append(picture, name);
          return { root: b, picture, name };
        }, (row, x) => {
          say(row.name, x.name);
          row.picture.hidden = !x.pic;
          if (x.pic && row.picture.src !== x.pic) row.picture.src = x.pic;
          if (x.from) row.root.style.setProperty('--from', x.from);
          if (x.to) row.root.style.setProperty('--to', x.to);
          row.root.setAttribute('aria-pressed', x.id === l.now ? 'true' : 'false');
          row.root.disabled = !app.can('look');
        });
      },
    };
  },
};

export const clips = {
  id: 'clips',
  name: 'Clips',
  icon: 'clip',
  parts: ['clips', 'app'],
  shown: (app) => !!app.get('clips'),

  make(app) {
    const root = el('div', 'c-page');
    const save = big('clip', 'Save clip', () => app.do('clip', {}, 'Clip saved'), 'go tall');
    const on = toggle('Keep the last moments', 'So that a press can save what just happened', (v) => app.do('clips-on', { on: v }));
    const length = choices('How long', [], () => {});
    const lengths = el('div');
    const kept = group('Kept', '');
    const list = el('div', 'c-people');
    const none = el('p', 'c-soft', 'No clip yet. Press Save clip right after something happened.');
    kept.root.append(list, none);
    root.append(save, on.root, lengths, kept.root);
    let made = '';
    let pick = length;
    return {
      root,
      draw() {
        const c = app.get('clips');
        if (!c) return;
        save.hidden = !app.can('clip');
        save.disabled = !c.wanted || !!c.saving;
        say(save.words, c.saving ? 'Saving' : c.wanted ? `Save the last ${c.seconds < 60 ? `${c.seconds} seconds` : `${c.seconds / 60} min`}` : 'Clips are off');
        on.root.hidden = !app.can('clips-on');
        on.set(!!c.wanted);
        const key = JSON.stringify(c.lengths || []);
        if (made !== key) {
          made = key;
          pick = choices('How long', (c.lengths || []).map((s) => [s, s < 60 ? `${s} s` : `${s / 60} min`]), (v) => app.do('clips-length', { seconds: v }));
          pick.root.classList.add('low', 'four');
          lengths.replaceChildren(pick.root);
        }
        lengths.hidden = !app.can('clips-length') || !c.wanted;
        pick.set(c.seconds);
        rows(list, c.kept || [], (k) => k.id, (k) => {
          const card = el('div', 'c-card');
          const words = el('span', 'c-words');
          const name = el('b');
          const sub = el('small');
          words.append(name, sub);
          const away = button('c-button icon', '');
          const say2 = el('span', '', '');
          away.append(icon('trash', 18), say2);
          away.setAttribute('aria-label', 'Delete this clip');
          sure(away, say2, 'Delete?', () => app.do('clip-remove', { id: k.id }, 'Clip deleted'));
          card.append(icon('clip', 22), words, away);
          return { root: card, name, sub, away };
        }, (row, k) => {
          say(row.name, k.game || 'A clip');
          say(row.sub, [k.seconds ? clock(k.seconds * 1000) : '', k.when || '', k.people || ''].filter(Boolean).join(' · '));
          row.away.hidden = !app.can('clip-remove');
        });
        none.hidden = (c.kept || []).length > 0;
        say(kept.sub, (c.kept || []).length ? 'Cut and share them in the app' : '');
      },
    };
  },
};

export const sound = {
  id: 'sound',
  name: 'Sound',
  icon: 'music',
  parts: ['sound', 'music', 'app'],
  shown: (app) => !!app.get('sound') || !!app.get('music'),

  make(app) {
    const root = el('div', 'c-page c-columns');
    const left = el('div', 'c-column');
    const right = el('div', 'c-column');
    const levels = group('How loud', 'On the device that plays');
    const list = el('div', 'c-levels');
    levels.root.append(list);
    left.append(levels.root);

    const music = group('Music in the room', '');
    const card = el('div', 'c-card c-song');
    const words = el('span', 'c-words');
    const title = el('b');
    const by = el('small');
    words.append(title, by);
    card.append(icon('music', 24), words);
    const control = el('div', 'c-row');
    const press = (name, what, label) => {
      const b = button('c-button icon tall', '', () => app.do('music', { what }));
      b.append(icon(name, 22));
      b.setAttribute('aria-label', label);
      return b;
    };
    const play = press('pause', 'toggle', 'Pause or go on');
    control.append(press('skip-back', 'previous', 'The song before'), play, press('skip', 'next', 'The next song'));
    const tracks = el('div', 'c-tracks');
    music.root.append(card, control, tracks);
    right.append(music.root);
    root.append(left, right);
    let playing = null;

    return {
      root,
      draw() {
        const s = app.get('sound') || [];
        levels.root.hidden = !s.length;
        rows(list, s, (v) => v.id, (v) => loudness(v.name, (value) => app.do('volume', { id: v.id, value })), (row, v) => row.set(v.value));
        const m = app.get('music');
        music.root.hidden = !m;
        if (!m) return;
        say(title, m.title || 'Nothing plays');
        say(by, m.by || '');
        control.hidden = !app.can('music') || !m.mayPlay;
        if (playing !== !!m.playing) {
          playing = !!m.playing;
          play.replaceChildren(icon(playing ? 'pause' : 'play', 22));
        }
        rows(tracks, m.tracks || [], (t) => `${t.index}:${t.title}`, (t) => {
          const b = button('c-track', '', () => app.do('music', { what: 'play', index: t.index }));
          const name = el('b');
          const who = el('small');
          b.append(name, who);
          return { root: b, name, who };
        }, (row, t) => {
          say(row.name, t.title);
          say(row.who, t.by || '');
          row.root.setAttribute('aria-current', t.index === m.current ? 'true' : 'false');
          row.root.disabled = control.hidden;
        });
      },
    };
  },
};

export const device = {
  id: 'device',
  name: 'Device',
  icon: 'monitor',
  parts: ['device', 'app'],
  shown: (app) => !!app.get('device'),

  make(app) {
    const root = el('div', 'c-page c-columns');
    const left = el('div', 'c-column');
    const right = el('div', 'c-column');
    const numbers = group('The connection', '');
    const list = el('dl', 'c-numbers');
    numbers.root.append(list);
    const picture = group('Picture', 'On the device that plays');
    const fit = choices('Picture', [['fit', 'Whole picture'], ['zoom', 'Zoom'], ['stretch', 'Stretch']], (v) => app.do('picture', { mode: v }));
    const full = toggle('Full screen', '', (on) => app.do('fullscreen', { on }));
    const stats = toggle('Statistics on the picture', '', (on) => app.do('stats', { on }));
    picture.root.append(fit.root, full.root, stats.root);
    left.append(numbers.root, picture.root);

    const power = group('Console', '');
    const wake = big('play', 'Wake it up', () => app.do('wake', {}, 'Waking it up'), 'go');
    power.root.append(wake);
    right.append(power.root);
    root.append(left, right);
    return {
      root,
      draw() {
        const d = app.get('device');
        if (!d) return;
        say(numbers.sub, d.name || '');
        rows(list, d.numbers || [], (n) => n.id, () => {
          const line = el('div');
          const name = el('dt');
          const value = el('dd');
          line.append(name, value);
          return { root: line, name, value };
        }, (row, n) => {
          say(row.name, n.name);
          say(row.value, n.value);
        });
        picture.root.hidden = !app.can('picture') || !d.picture;
        fit.set(d.picture);
        full.root.hidden = d.fullscreen === undefined || !app.can('fullscreen');
        full.set(!!d.fullscreen);
        stats.root.hidden = d.stats === undefined || !app.can('stats');
        stats.set(!!d.stats);
        power.root.hidden = !d.asleep || !app.can('wake');
        say(power.sub, 'It sleeps');
      },
    };
  },
};

/** Everything a device of one's own could show on a button (buttons.js), by what the app has now. */
export function pressable(app) {
  const out = [];
  const add = (id, sign, kind, name, press, on = false, picture = '') => out.push({ id, sign, kind, name, press, on, picture });
  const l = app.get('live');
  if (l && app.can('scene')) {
    for (const s of l.scenes || []) add(`scene:${s.id}`, 'monitor', 'Scene', s.name, () => app.do('scene', { id: s.id }, `${s.name} is on air`), s.id === l.scene, app.get(`scene.${s.id}`) || '');
  }
  const c = app.get('clips');
  if (c && c.wanted && app.can('clip')) add('clip', 'clip', 'Clip', 'Save clip', () => app.do('clip', {}, 'Clip saved'));
  const s = app.get('session');
  if (s && s.mic && app.can('mic')) add('mic', s.mic.on ? 'mic' : 'mic-off', 'Microphone', s.mic.on ? 'On' : 'Off', () => app.flipMic(), !s.mic.on);
  if (s && s.camera && app.can('camera')) add('camera', 'camera', 'Webcam', s.camera.on ? 'On' : 'Off', () => app.do('camera', { on: !s.camera.on }), s.camera.on);
  const q = app.get('queue');
  if (q && q.on && app.can('round-over')) add('round-over', 'check', 'Queue', 'Round over', () => app.do('round-over', {}, 'Round over'));
  const a = app.get('alerts');
  if (a && app.can('alert-skip')) add('alert-skip', 'skip', 'Alerts', 'Skip', () => app.do('alert-skip'));
  if (a && app.can('alert-pause')) add('alert-pause', 'pause', 'Alerts', a.paused ? 'On hold' : 'Hold', () => app.do('alert-pause', { on: !a.paused }), !!a.paused);
  const r = app.get('room');
  if (r && app.can('next-turn') && r.control && r.control.policy === 'turns') add('next-turn', 'gamepad', 'Room', 'Next turn', () => app.do('next-turn'));
  if (r && app.can('lock')) add('lock', 'lock', 'Room', r.locked ? 'Closed' : 'Nobody new', () => app.do('lock', { locked: !r.locked }), !!r.locked);
  if (app.can('emote')) for (const e of app.get('emotes') || []) add(`emote:${e.pack}:${e.index}`, 'heart', 'Emote', e.name, () => app.do('emote', { pack: e.pack, index: e.index }), false, app.get(`emote.${e.pack}.${e.index}`) || '');
  const m = app.get('music');
  if (m && m.mayPlay && app.can('music')) {
    add('music:toggle', m.playing ? 'pause' : 'play', 'Music', m.playing ? 'Pause' : 'Play', () => app.do('music', { what: 'toggle' }));
    add('music:next', 'skip', 'Music', 'Next song', () => app.do('music', { what: 'next' }));
  }
  if (app.can('overlay')) for (const o of app.get('overlays') || []) add(`overlay:${o.id}`, 'layers', 'Overlay', o.name, () => app.do('overlay', { id: o.id, on: !o.on }), !!o.on);
  if (app.can('place') && l) for (const p of l.places || []) add(`place:${p.id}`, 'broadcast', 'Live', p.name, () => app.do('place', { id: p.id, on: !p.on }), !!p.on);
  return out;
}

