// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Your clip in the phone, tablet and TV apps (clip.html, mobile/): the page's own window (dialog.js) filling the
// app's screen. The app keeps the clips (the core's ct_clip_save) and serves their files at /clips/<id>.ctclip;
// this page draws them and encodes the video's picture, and the app makes the sound and the MP4 of it
// (ct_clip_video_*), saves it and opens its share sheet.
//
//   app -> page  ctClips.load({kept: [{id, thumb, seconds}], id, supporter, look, packs, save, share, cannot})
//                  the kept clips, the newest first, and the one to open; `look`: what was chosen last; `packs`: the
//                  emote packs the player has; whether "Save video" and "Share…" are there; what to say where this
//                  system cannot make a video
//   app -> page  ctClips.plates(text), plateArt(base64), emotePack(base64), entrance(base64)
//                  what the page asked for ({type: 'plates'}, 'plateArtWanted', 'emotePackWanted', 'entranceWanted'),
//                  fetched and checked by the app, as for the display (hudapp.js)
//   app -> page  ctClips.made(ok)       the file after `end` is there, or could not be made
//   app -> page  ctClips.done(words)    the video was saved or shared: what to say ("" for nothing)
//   app -> page  ctClips.failed(words)  it could not be
//   app -> page  ctClips.back()         the phone's Back: a video under way stops, else {type: 'close'}
//   app -> page  ctClips.key(name)      a controller's button as a key (iPhone, iPad): ArrowUp…, Enter, Escape
//   page -> app  {type: 'ready'}, {type: 'look', look}, {type: 'remove', id}, {type: 'close'}
//                {type: 'begin', id, from, to, width, height, game, voice, silent}: the volumes in percent, one bit for
//                each slot that is not heard; {type: 'sound', ms, gain, data: base64} an emote's own sound (48 kHz,
//                stereo, 16 bit) at a moment of the clip's clock; then for each picture in order
//                {type: 'picture', us, key, data: base64} (Annex B), {type: 'end', us} or {type: 'stop'}
//                {type: 'save' | 'share', name}  the video just made
//                {type: 'opened', problem}  a clip is on the page, or why not, or why no video can be made (for the app's log)

import { addEmotePack, readEmotePackBody, setEmotePackSource } from '../emotepacks.js';
import { addEntrance, readEntranceBody, setEntranceSource } from '../entrancefiles.js';
import { addPlates } from '../nameplates.js';
import { addCheckedPlateArt, setPlateArtSource } from '../platesart.js';
import { CLIP_KEY, Clip, PIECE } from './core.js';
import { openClipDialog } from './dialog.js';

const native = typeof window !== 'undefined' ? window.CtNative : null;

function post(message) {
  if (window.webkit && window.webkit.messageHandlers && window.webkit.messageHandlers.ct) {
    window.webkit.messageHandlers.ct.postMessage(message);
  } else if (native) {
    native.post(JSON.stringify(message));
  }
}

// The app fetches and checks them, for web views that cannot
setEmotePackSource((pack) => post({ type: 'emotePackWanted', pack }));
setPlateArtSource((id, part) => post({ type: 'plateArtWanted', id, part }));
setEntranceSource((entrance) => post({ type: 'entranceWanted', entrance }));
const bytes = (text) => Uint8Array.from(atob(text), (c) => c.charCodeAt(0));

/** The nameplates' list: a clip opens once it is here, or after a moment without it. */
let platesHere = null;
const plates = new Promise((resolve) => {
  platesHere = resolve;
  setTimeout(resolve, 1500);
});

export function base64(data) {
  let s = '';
  for (let i = 0; i < data.length; i += 0x8000) s += String.fromCharCode.apply(null, data.subarray(i, i + 0x8000));
  return btoa(s);
}

let open = null;
let kept = [];
let now = '';
let waiting = null; // the app's answer to `end`, `save` or `share`
let context = null;
let shown = null;

const answer = () => new Promise((resolve, reject) => { waiting = { resolve, reject }; });

const sink = {
  begin: (o) => {
    const { sound } = o;
    post({ type: 'begin', id: now, from: o.fromMs, to: o.toMs, width: o.width, height: o.height, game: sound.game, voice: sound.voice,
      silent: sound.silent.reduce((bits, slot) => bits | 1 << slot, 0) });
    // The emotes' and entrances' own sounds, as samples: the app mixes them in
    for (const e of sound.extra) post({ type: 'sound', ms: e.ms, gain: Math.round(e.gain), data: base64(new Uint8Array(e.samples.buffer, e.samples.byteOffset, e.samples.byteLength)) });
  },
  picture: (data, us, key) => post({ type: 'picture', us, key, data: base64(data) }),
  end: (us) => {
    const done = answer();
    post({ type: 'end', us });
    return done;
  },
  stop: () => post({ type: 'stop' }),
};

const then = (type) => (made, name) => {
  const done = answer();
  post({ type, name });
  return done;
};

function settle(how, what) {
  const w = waiting;
  waiting = null;
  if (w) w[how](what);
}

window.ctClips = {
  plates(text) {
    try {
      addPlates(JSON.parse(text).plates);
    } catch (e) {
      // none, then
    }
    platesHere();
  },
  plateArt(data) {
    if (data) addCheckedPlateArt(data).catch(() => {});
  },
  emotePack(data) {
    if (data) readEmotePackBody(bytes(data)).then((read) => read.pack && addEmotePack(read.pack));
  },
  entrance(data) {
    if (data) readEntranceBody(bytes(data)).then((read) => read.entrance && addEntrance(read.entrance));
  },
  async load(o) {
    await plates;
    kept = o.kept || [];
    if (open) open.element.remove();
    open = openClipDialog({
      kept: () => kept,
      load: async (id) => {
        now = id;
        const answered = await fetch(`/clips/${id}.ctclip`);
        if (!answered.ok) throw new Error('This clip cannot be read any more.');
        shown = Clip.read(new Uint8Array(await answered.arrayBuffer()));
        return shown;
      },
      remove: (id) => {
        kept = kept.filter((k) => k.id !== id);
        post({ type: 'remove', id });
      },
      id: o.id || (kept[0] && kept[0].id) || '',
      supporter: !!o.supporter,
      look: o.look || '',
      onLook: (look) => post({ type: 'look', look }),
      packs: () => o.packs || ['free'],
      save: o.save === false ? null : then('save'),
      share: o.share === false ? null : then('share'),
      sink,
      cannot: o.cannot || '',
      audio: () => {
        // Made at the first press of Play: before one, no system lets a page sound
        if (!context) context = new (window.AudioContext || window.webkitAudioContext)();
        if (context.state === 'suspended') context.resume().catch(() => {});
        return context;
      },
      onOpened: (problem) => post({ type: 'opened', problem }),
      page: document.body,
      onClose: () => {
        open = null;
        post({ type: 'close' });
      },
    });
  },
  /**
   * The apps' tests: an emulator's web view has no H.264 encoder, so the clip's own pictures go to the app as they
   * are, for its half of the work (the sound, the file, where it is saved).
   */
  async test() {
    const config = shown.pieces.find((p) => p.kind === PIECE.Config).data;
    const pictures = shown.pieces.filter((p) => p.kind === PIECE.Video);
    const from = pictures.findIndex((p) => (p.flags & CLIP_KEY) && p.ms >= shown.startMs);
    const first = pictures[from];
    sink.begin({ fromMs: first.ms, toMs: shown.endMs, sound: { game: 100, voice: 100, silent: [], extra: [] }, width: 1280, height: 720 });
    for (const p of pictures.slice(from)) {
      const key = (p.flags & CLIP_KEY) !== 0;
      const data = new Uint8Array((key ? config.length : 0) + p.data.length);
      if (key) data.set(config);
      data.set(p.data, data.length - p.data.length);
      sink.picture(data, (p.ms - first.ms) * 1000, key);
    }
    await sink.end((shown.endMs - first.ms) * 1000);
    await then('save')(null, 'Clip test.mp4');
  },
  /** A clip's small picture that came after the page was open. */
  thumb(id, thumb) {
    const k = kept.find((c) => c.id === id);
    if (k) k.thumb = thumb;
    for (const img of document.querySelectorAll(`img[data-clip="${id}"]`)) img.src = thumb;
  },
  made: (ok) => (ok ? settle('resolve', { made: true }) : settle('reject', new Error('The video could not be made.'))),
  done: (words) => settle('resolve', words || ''),
  failed: (words) => settle('reject', new Error(words || 'The video could not be saved.')),
  /** A controller on an iPhone, whose web view has none: its arrows, Enter (Cross) and Escape (Circle). */
  key(key) {
    const at = document.activeElement;
    if (key === 'Escape') window.ctClips.back();
    else if (key === 'Enter') at && at !== document.body && at.click();
    else (open ? open.element : document.body).dispatchEvent(new KeyboardEvent('keydown', { key, bubbles: true, cancelable: true }));
  },
  back() {
    if (open) open.back();
    else post({ type: 'close' });
  },
};

// The remote comes into the page: Android's web view puts it on the first button then, the ×, and OK would close it
let entered = false;
window.addEventListener('focus', () => {
  if (entered) return;
  entered = true;
  setTimeout(() => open && open.focus(), 50);
});

post({ type: 'plates' });
post({ type: 'ready' });
