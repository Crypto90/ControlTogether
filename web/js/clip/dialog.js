// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Your clip (docs/clips.md), as the app's gui/src/qml/ClipDialog.qml: one of the kept clips to cut, wide or
// upright, with what is in it, and its video. draw.js draws the preview the way make.js makes the video. The
// phone and TV apps show this page too (clipapp.js), with the clips the app kept.

import { button, el } from '../dom.js';
import { toggle } from '../setparts.js';
import { CLIP_RATE, FORMAT, mixClip } from './core.js';
import { ClipRender, sizeFor } from './draw.js';
import { cannotMake, makeVideo } from './make.js';

const STRIP = 12;
const SHORTEST = 1000;
const PLAY = '<svg width="26" height="26" viewBox="0 0 24 24" fill="currentColor" aria-hidden="true"><path d="M8 5.5v13l10.500-6.500z"/></svg>';

const time = (ms) => {
  const s = Math.round(ms / 1000);
  return `${Math.floor(s / 60)}:${String(s % 60).padStart(2, '0')}`;
};

/** "Nova, Leo and Mia". */
export function othersOf(clip) {
  const names = clip.people().filter((p) => !p.self && !p.leftOut && p.name).map((p) => p.name);
  return names.length > 1 ? `${names.slice(0, -1).join(', ')} and ${names[names.length - 1]}` : names[0] || '';
}

/** A video's file name: the game, the day, the format. */
export function videoName(clip, format, when = new Date(clip.madeMs)) {
  const two = (n) => String(n).padStart(2, '0');
  const game = (clip.game || 'Clip').replace(/[\\/:*?"<>|\u0000-\u001f]/g, '').trim() || 'Clip';
  return `${game} ${when.getFullYear()}-${two(when.getMonth() + 1)}-${two(when.getDate())} ${two(when.getHours())}.${two(when.getMinutes())}${format === FORMAT.Upright ? ' upright' : ''}.mp4`;
}

/** What was chosen last, and who may leave the mark out. */
export function readLook(saved, supporter) {
  let s = {};
  try {
    s = JSON.parse(saved || '{}') || {};
  } catch (e) {
    // the usual ones, then
  }
  return {
    format: s.format === 1 ? 1 : 0, layout: [0, 1, 2].includes(s.layout) ? s.layout : 0, cams: s.cams !== false, names: s.names !== false,
    voices: s.voices !== false, mark: !supporter || s.mark !== false, focus: 0.5,
  };
}

/**
 * @param {object} o
 * @param {() => Array<{id: string, thumb: string, seconds: number}>} o.kept the kept clips, the newest first
 * @param {(id: string) => Promise<import('./core.js').Clip>} o.load
 * @param {(id: string) => void} o.remove
 * @param {string} o.id the one to open
 * @param {boolean} o.supporter
 * @param {string} o.look what was chosen last (a string from onLook)
 * @param {(look: string) => void} o.onLook
 * @param {((blob: Blob, name: string) => Promise<string>)|null} o.save saves the video; what to say then
 * @param {((blob: Blob, name: string) => Promise<string>)|null} o.share hands it to the system's share sheet, where there is one
 * @param {object} [o.sink] who makes the sound and the file (make.js); the video is what its end() gives then
 * @param {string} [o.cannot] what to say where no video can be made, instead of the page's words
 * @param {string} [o.logo]
 * @param {() => AudioContext|null} o.audio
 * @param {HTMLElement} [o.page] a page of its own (the phone apps) instead of a dialog over the game
 * @param {() => void} [o.onClose]
 * @param {(problem: string) => void} [o.onOpened] the clip is on the page, or why not
 */
export function openClipDialog(o) {
  const d = el(o.page ? 'div' : 'dialog', `dialog modal-card clip-dialog${o.page ? ' clip-page' : ''}`);
  d.setAttribute('aria-labelledby', 'clip-title');
  const badge = el('div', 'modal-badge app');
  const logo = el('img', '');
  logo.src = o.logo || 'img/logo.svg';
  logo.alt = '';
  badge.append(logo);
  const kicker = el('div', 'modal-kicker', '\u00a0');
  const h = el('h2', '', 'Your clip');
  h.id = 'clip-title';
  const titles = el('div', 'modal-titles');
  titles.append(kicker, h);
  const x = button('modal-x', '×', () => close());
  x.setAttribute('aria-label', 'Close');
  const head = el('div', 'modal-head');
  head.append(badge, titles, x);

  const look = readLook(o.look, o.supporter);
  const keep = () => o.onLook(JSON.stringify({ format: look.format, layout: look.layout, cams: look.cams, names: look.names, voices: look.voices, mark: look.mark }));

  // ---- the clip itself
  const box = el('div', 'clip-view');
  const canvas = el('canvas', 'clip-picture');
  const playButton = button('clip-play', '', () => (playing ? pause() : play()));
  playButton.innerHTML = PLAY;
  playButton.setAttribute('aria-label', 'Play');
  const over = el('div', 'clip-making');
  const overText = el('b', '');
  const overBar = el('i', '');
  const bar = el('div', 'clip-bar');
  bar.append(overBar);
  over.append(overText, bar);
  over.hidden = true;
  const problem = el('p', 'clip-problem');
  problem.hidden = true;
  box.append(canvas, playButton, problem, over);

  // ---- what of it
  const cut = el('div', 'clip-cut');
  const fromText = el('span', 'clip-time');
  const toText = el('span', 'clip-time end');
  const track = el('div', 'clip-track');
  const strip = el('div', 'clip-strip');
  const shadeA = el('i', 'clip-shade');
  const shadeB = el('i', 'clip-shade');
  const frameBox = el('i', 'clip-frame');
  const needle = el('i', 'clip-needle');
  const ends = [0, 1].map((i) => {
    const e = button('clip-end', '');
    e.setAttribute('role', 'slider');
    e.setAttribute('aria-label', i ? 'Where the clip ends' : 'Where the clip begins');
    return e;
  });
  track.append(strip, shadeA, shadeB, frameBox, needle, ...ends);
  cut.append(fromText, track, toText);

  // ---- what it becomes
  const side = el('div', 'clip-side');
  const choices = (cls, label) => {
    const g = el('div', cls);
    g.setAttribute('role', 'radiogroup');
    g.setAttribute('aria-label', label);
    return g;
  };
  const formats = choices('clip-formats', 'Format');
  const formatButtons = [['Wide', 'YouTube, TV', 'w'], ['Upright', 'Shorts, Reels', 'u']].map(([title, words, shape], i) => {
    const b = button('clip-choice', '', () => {
      look.format = i;
      changed();
    });
    const t = el('span', '');
    t.append(el('b', '', title), el('small', '', words));
    b.append(el('i', 'clip-shape ' + shape), t);
    b.setAttribute('role', 'radio');
    formats.append(b);
    return b;
  });
  const layouts = choices('clip-layouts', 'Layout');
  const layoutButtons = ['Friends', 'Whole game', 'Game only'].map((title, i) => {
    const b = button('clip-choice clip-layout', '', () => {
      look.layout = i;
      changed();
    });
    const c = el('canvas', '');
    c.width = 162;
    c.height = 288;
    b.append(c, el('b', '', title));
    b.setAttribute('role', 'radio');
    layouts.append(b);
    b.picture = c;
    return b;
  });
  const dragHint = el('p', 'clip-hint', 'Drag the picture to choose what you see of the game.');
  const switches = el('div', 'clip-switches');
  const line = (name, title, words) => {
    const t = toggle(title, look[name], (on) => {
      look[name] = on;
      changed(name === 'voices');
    });
    const r = el('label', 'clip-switch');
    const w = el('span', '');
    w.append(el('b', '', title), el('small', '', words));
    r.append(w, t);
    switches.append(r);
    return r;
  };
  const lines = {
    cams: line('cams', 'Webcams', 'Everybody who has one on'),
    voices: line('voices', 'Voices', 'Your friends and you'),
    names: line('names', 'Names', 'Who is who'),
  };
  if (o.supporter) lines.mark = line('mark', 'Made with ControlTogether', 'Small in the corner of the picture');
  side.append(formats, layouts, dragHint, switches);

  const stage = el('div', 'clip-stage');
  stage.append(box, cut);
  const main = el('div', 'clip-main');
  main.append(stage, side);
  const said = el('p', 'clip-said');
  said.setAttribute('role', 'status');
  const shelf = el('div', 'clip-shelf');
  const body = el('div', 'modal-body clip-body');
  body.append(main, shelf);

  const stopOrClose = button('modal-btn secondary', 'Close', () => (making ? (making.stopped = true) : close()));
  const saveButton = o.save ? button(`modal-btn ${o.share ? 'secondary' : 'primary'}`, 'Save video', () => make(o.save)) : null;
  const shareButton = o.share ? button('modal-btn primary', 'Share…', () => make(o.share)) : null;
  const foot = el('div', 'modal-foot');
  foot.append(stopOrClose, ...[saveButton, shareButton].filter(Boolean));
  // What it says stands over the answers, where one sees it without scrolling
  d.append(head, body, said, foot);

  // ------------------------------------------------------------------ the open clip
  let clip = null;
  let render = null;
  let opened = '';
  let turn = 0; // another clip was opened meanwhile
  let length = 0;
  let from = 0;
  let to = 0;
  let at = 0;
  let playing = null;
  let making = null;
  let made = null; // {key, blob}: the same video saved and then shared is made once
  let drawing = false;
  let wanted = false;
  let mix = null;

  const focusMatters = () => look.format === FORMAT.Upright && look.layout !== 1;

  async function show() {
    wanted = true;
    if (drawing || !render) return;
    drawing = true;
    const mine = render;
    while (wanted && mine === render) {
      wanted = false;
      const size = box.getBoundingClientRect();
      const dpr = Math.min(2, window.devicePixelRatio || 1);
      const [w, hh] = sizeFor(look.format, Math.max(320, size.width * dpr), Math.max(320, size.height * dpr));
      // Drawn beside it and shown whole: a canvas that changes its size is empty for a moment
      const next = show.canvas || (show.canvas = document.createElement('canvas'));
      if (next.width !== w || next.height !== hh) {
        next.width = w;
        next.height = hh;
      }
      try {
        await mine.draw(next.getContext('2d', { alpha: false }), clip.startMs + at, look, w, hh);
      } catch (e) {
        break;
      }
      if (mine !== render) break;
      if (canvas.width !== w || canvas.height !== hh) {
        canvas.width = w;
        canvas.height = hh;
      }
      canvas.getContext('2d', { alpha: false }).drawImage(next, 0, 0);
      canvas.dataset.format = look.format === FORMAT.Wide ? 'wide' : 'upright';
    }
    drawing = false;
    if (wanted && render) show();
  }

  function place() {
    const part = (ms) => `${length ? ms / length * 100 : 0}%`;
    fromText.textContent = length ? time(from) : '';
    toText.textContent = length ? time(to) : '';
    shadeA.style.width = part(from);
    shadeB.style.left = part(to);
    frameBox.style.left = part(from);
    frameBox.style.width = part(to - from);
    needle.style.left = part(at);
    ends[0].style.left = part(from);
    ends[1].style.left = part(to);
    ends.forEach((e, i) => {
      e.setAttribute('aria-valuemin', '0');
      e.setAttribute('aria-valuemax', String(Math.round(length / 1000)));
      e.setAttribute('aria-valuenow', String(Math.round((i ? to : from) / 1000)));
      e.setAttribute('aria-valuetext', time(i ? to : from));
    });
  }

  function refresh() {
    formatButtons.forEach((b, i) => {
      b.classList.toggle('on', look.format === i);
      b.setAttribute('aria-checked', String(look.format === i));
    });
    layoutButtons.forEach((b, i) => {
      b.classList.toggle('on', look.layout === i);
      b.setAttribute('aria-checked', String(look.layout === i));
    });
    layouts.hidden = look.format !== FORMAT.Upright;
    dragHint.hidden = !focusMatters();
    box.classList.toggle('drag', focusMatters());
    const busy = !!making;
    for (const b of [saveButton, shareButton]) if (b) b.disabled = busy || !render || !!cannot;
    stopOrClose.textContent = busy ? 'Stop' : 'Close';
    playButton.hidden = !render || !!playing || busy;
    over.hidden = !busy;
    body.classList.toggle('busy', busy);
  }

  function changed(sound = false) {
    keep();
    made = null;
    said.textContent = '';
    said.classList.remove('good');
    refresh();
    show();
    if (sound) {
      mix = null;
      if (playing) {
        pause();
        play();
      }
    }
  }

  function seek(ms) {
    at = Math.max(0, Math.min(length, ms));
    if (playing) {
      pause();
      play();
    }
    place();
    show();
  }

  function setEnd(i, ms) {
    if (i) to = Math.max(Math.min(length, from + SHORTEST), Math.min(length, ms));
    else from = Math.max(0, Math.min(to - SHORTEST, ms));
    made = null;
    pause();
    seek(i ? to : from);
  }

  // ------------------------------------------------------------------ playing
  function play() {
    if (!render || playing) return;
    if (at < from || at >= to - 30) at = from;
    const audio = o.audio();
    let source = null;
    if (audio) {
      if (!mix) {
        const samples = mixClip(clip, clip.startMs, clip.endMs, { voices: look.voices });
        mix = audio.createBuffer(2, Math.max(1, samples.length / 2), CLIP_RATE);
        for (let c = 0; c < 2; c++) {
          const plane = mix.getChannelData(c);
          for (let i = 0; i < plane.length; i++) plane[i] = samples[i * 2 + c] / 32768;
        }
      }
      source = audio.createBufferSource();
      source.buffer = mix;
      source.connect(audio.destination);
      source.start(0, at / 1000, (to - at) / 1000);
    }
    const run = { source, from: at, started: performance.now() };
    playing = run;
    const step = () => {
      if (playing !== run) return;
      at = run.from + performance.now() - run.started;
      if (at >= to) {
        pause();
        at = from;
      }
      place();
      show();
      if (playing === run) requestAnimationFrame(step);
    };
    requestAnimationFrame(step);
    refresh();
  }

  function pause() {
    if (!playing) return;
    if (playing.source) {
      try {
        playing.source.stop();
      } catch (e) {
        // it had ended
      }
    }
    playing = null;
    refresh();
  }

  // ------------------------------------------------------------------ opening one
  async function open(id) {
    if (id === opened) return;
    const mine = ++turn;
    pause();
    if (render) render.close();
    render = null;
    clip = null;
    opened = id;
    mix = null;
    made = null;
    length = from = to = at = 0;
    said.textContent = '';
    problem.hidden = true;
    kicker.textContent = '\u00a0';
    box.classList.add('wait');
    strip.replaceChildren();
    showShelf();
    place();
    refresh();
    let next = null;
    let r = null;
    try {
      next = await o.load(id);
      r = new ClipRender(next, o.icon);
      await r.open();
    } catch (e) {
      if (r) r.close();
      if (mine !== turn) return;
      box.classList.remove('wait');
      problem.textContent = r && e && e.message ? e.message : 'This clip cannot be read any more.';
      problem.hidden = false;
      if (o.onOpened) o.onOpened(problem.textContent);
      return;
    }
    if (mine !== turn) {
      r.close();
      return;
    }
    clip = next;
    render = r;
    length = to = clip.length;
    box.classList.remove('wait');
    const who = othersOf(clip);
    kicker.textContent = clip.game && who ? `${clip.game} with ${who}` : who ? `With ${who}` : clip.game || '\u00a0';
    lines.cams.hidden = !clip.cams().length;
    lines.voices.hidden = !clip.pieces.some((p) => p.kind === 3 && p.track >= 16);
    place();
    refresh();
    // The finished video is what one came for: its button has the keys and the controller once it can be pressed
    if (!d.contains(document.activeElement) || document.activeElement === x || document.activeElement === d) (shareButton || saveButton).focus();
    show();
    small(mine, next);
    if (o.onOpened) o.onOpened('');
  }

  /** The small pictures, from a decoder of their own: each layout, then along the clip. */
  async function small(mine, of) {
    const r = new ClipRender(of, o.icon);
    try {
      await r.open();
      const plain = { format: FORMAT.Upright, layout: 0, cams: true, names: true, focus: 0.5, mark: false };
      // In one go from its beginning to its end: a clip is only decoded forwards
      for (let i = 0; i < STRIP; i++) {
        for (const [k, b] of i === STRIP / 2 ? layoutButtons.entries() : []) {
          if (mine === turn) await r.draw(b.picture.getContext('2d'), of.startMs + of.length / 2, { ...plain, layout: k }, 162, 288);
        }
        if (mine !== turn) return;
        const c = el('canvas', '');
        c.width = 160;
        c.height = 90;
        await r.draw(c.getContext('2d'), of.startMs + of.length * (2 * i + 1) / (2 * STRIP), { ...plain, format: FORMAT.Wide, cams: false, names: false }, 160, 90);
        if (mine === turn) strip.append(c);
      }
    } catch (e) {
      // the page works without them
    } finally {
      r.close();
    }
  }

  function showShelf() {
    const kept = o.kept();
    shelf.replaceChildren();
    shelf.hidden = kept.length < 2;
    if (kept.length < 2) return;
    const row = el('div', 'clip-kept');
    for (const k of kept) {
      const one = el('div', 'clip-one' + (k.id === opened ? ' on' : ''));
      const pick = button('clip-pick', '', () => !making && open(k.id));
      const img = el('img', '');
      if (k.thumb) img.src = k.thumb;
      img.dataset.clip = k.id;
      img.alt = '';
      pick.append(img, el('small', '', time(k.seconds * 1000)));
      pick.setAttribute('aria-label', `A clip of ${k.seconds} seconds`);
      const gone = button('clip-remove', '×', () => {
        if (making) return;
        const list = o.kept();
        const i = list.findIndex((c) => c.id === k.id);
        const then = list[i + 1] || list[i - 1];
        o.remove(k.id);
        if (k.id !== opened) showShelf();
        else if (then) open(then.id);
        else close();
      });
      gone.setAttribute('aria-label', 'Remove this clip');
      gone.title = 'Remove this clip';
      one.append(pick, gone);
      row.append(one);
    }
    shelf.append(el('b', '', 'Your clips'), row);
  }

  // ------------------------------------------------------------------ the video
  async function make(then) {
    if (!render || making) return;
    pause();
    const mine = clip;
    const name = videoName(clip, look.format);
    const key = JSON.stringify([opened, from, to, look]);
    said.textContent = '';
    said.classList.remove('good');
    try {
      if (!made || made.key !== key) {
        making = { stopped: false };
        const run = making;
        overText.textContent = 'Making the video…';
        overBar.style.width = '2%';
        refresh();
        // The pressed button is off now: the keys, the remote and the controller have Stop meanwhile
        stopOrClose.focus();
        const blob = await makeVideo(mine, { fromMs: mine.startMs + from, toMs: mine.startMs + to, look: { ...look }, voices: look.voices }, (part) => {
          overText.textContent = `Making the video… ${Math.round(part * 100)} %`;
          overBar.style.width = `${Math.max(2, part * 100)}%`;
        }, run, o.icon, o.sink || null);
        making = null;
        refresh();
        if (!blob) return;
        made = { key, blob };
      }
      const words = await then(made.blob, name);
      if (words) {
        said.textContent = words;
        said.classList.add('good');
      }
    } catch (e) {
      making = null;
      said.textContent = e && e.message ? e.message : 'The video could not be made.';
    }
    refresh();
    const pressed = then === o.share ? shareButton : saveButton;
    if (d.isConnected && (document.activeElement === stopOrClose || !d.contains(document.activeElement))) pressed.focus();
  }

  function close() {
    if (making) making.stopped = true;
    if (!o.page && d.open) d.close();
    else finish();
  }

  function finish() {
    turn++;
    pause();
    if (render) render.close();
    render = null;
    removeEventListener('resize', show);
    d.remove();
    if (o.onClose) o.onClose();
  }

  // ------------------------------------------------------------------ fingers, mouse, keys
  const along = (e) => {
    const r = track.getBoundingClientRect();
    return (e.clientX - r.left) / r.width * length;
  };
  ends.forEach((e, i) => {
    e.addEventListener('pointerdown', (ev) => {
      if (!length || making) return;
      ev.stopPropagation();
      e.setPointerCapture(ev.pointerId);
      e.dragging = true;
    });
    e.addEventListener('pointermove', (ev) => e.dragging && setEnd(i, along(ev)));
    for (const name of ['pointerup', 'pointercancel']) e.addEventListener(name, () => { e.dragging = false; });
    e.addEventListener('keydown', (ev) => {
      const by = ev.key === 'ArrowLeft' ? -500 : ev.key === 'ArrowRight' ? 500 : 0;
      if (!by || !length || making) return;
      ev.preventDefault();
      ev.stopPropagation();
      setEnd(i, (i ? to : from) + by);
    });
  });
  let scrubbing = false;
  track.addEventListener('pointerdown', (ev) => {
    if (!length || making) return;
    track.setPointerCapture(ev.pointerId);
    scrubbing = true;
    seek(along(ev));
  });
  track.addEventListener('pointermove', (ev) => scrubbing && seek(along(ev)));
  for (const name of ['pointerup', 'pointercancel']) track.addEventListener(name, () => { scrubbing = false; });

  // A tap plays and pauses; where only a part of the game fits, dragging moves that part
  let grip = null;
  box.addEventListener('pointerdown', (ev) => {
    if (!render || making || ev.target.closest('button')) return;
    box.setPointerCapture(ev.pointerId);
    grip = { x: ev.clientX, focus: look.focus, moved: false };
  });
  box.addEventListener('pointermove', (ev) => {
    if (!grip || !focusMatters() || (!grip.moved && Math.abs(ev.clientX - grip.x) < 6)) return;
    grip.moved = true;
    look.focus = Math.max(0, Math.min(1, grip.focus - (ev.clientX - grip.x) / (canvas.getBoundingClientRect().width || 1)));
    made = null;
    show();
  });
  box.addEventListener('pointerup', () => {
    if (grip && !grip.moved) playing ? pause() : play();
    grip = null;
  });
  box.addEventListener('pointercancel', () => { grip = null; });

  // The arrows go from one thing to the next, as a controller's and a remote's do
  d.addEventListener('keydown', (e) => {
    e.stopPropagation();
    if (e.key === 'Escape' && making) {
      e.preventDefault();
      making.stopped = true;
      return;
    }
    const back = e.key === 'ArrowLeft' || e.key === 'ArrowUp';
    if (!back && e.key !== 'ArrowRight' && e.key !== 'ArrowDown') return;
    const all = Array.from(d.querySelectorAll('button, input')).filter((b) => !b.disabled && b.offsetParent && !b.classList.contains('clip-end'));
    const i = all.indexOf(document.activeElement);
    const next = all[Math.max(0, Math.min(all.length - 1, i < 0 ? 0 : i + (back ? -1 : 1)))];
    if (next) {
      next.focus();
      next.scrollIntoView({ block: 'nearest' });
    }
    e.preventDefault();
  });
  d.addEventListener('cancel', (e) => {
    if (making) e.preventDefault();
  });
  if (!o.page) d.addEventListener('close', finish);

  let cannot = '';
  cannotMake().then((words) => {
    cannot = words && o.cannot ? o.cannot : words;
    if (cannot) said.textContent = cannot;
    if (cannot && o.onOpened) o.onOpened(cannot);
    refresh();
  });
  addEventListener('resize', show);
  (o.page || document.body).append(d);
  if (!o.page) d.showModal();
  open(o.id);
  (shareButton || saveButton).focus();
  return {
    element: d,
    close,
    open,
    /** The answer one came for has the focus; where no video can be made, Close. */
    focus: () => [shareButton, saveButton, stopOrClose].find((b) => b && !b.disabled).focus(),
    /** A phone's Back: a video under way is stopped, then the page closes. */
    back: () => {
      if (making) making.stopped = true;
      else close();
    },
  };
}
