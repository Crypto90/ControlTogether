// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Your clip in the phone, tablet and TV apps (clip.html, mobile/): the page's own window (dialog.js) filling the
// app's screen. The app keeps the clips (the core's ct_clip_save) and serves their files at /clips/<id>.ctclip;
// this page draws them and encodes the video's picture, and the app makes the sound and the MP4 of it
// (ct_clip_video_*), saves it and opens its share sheet.
//
//   app -> page  ctClips.load({kept: [{id, thumb, seconds}], id, supporter, look, save, share, cannot})
//                  the kept clips, the newest first, and the one to open; `look`: what was chosen last; whether
//                  "Save video" and "Share…" are there; what to say where this system cannot make a video
//   app -> page  ctClips.made(ok)       the file after `end` is there, or could not be made
//   app -> page  ctClips.done(words)    the video was saved or shared: what to say ("" for nothing)
//   app -> page  ctClips.failed(words)  it could not be
//   app -> page  ctClips.back()         the phone's Back: a video under way stops, else {type: 'close'}
//   app -> page  ctClips.key(name)      a controller's button as a key (iPhone, iPad): ArrowUp…, Enter, Escape
//   page -> app  {type: 'ready'}, {type: 'look', look}, {type: 'remove', id}, {type: 'close'}
//                {type: 'begin', id, from, to, voices, width, height}, then for each picture in order
//                {type: 'picture', us, key, data: base64} (Annex B), {type: 'end', us} or {type: 'stop'}
//                {type: 'save' | 'share', name}  the video just made
//                {type: 'opened', problem}  a clip is on the page, or why not, or why no video can be made (for the app's log)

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
  begin: (o) => post({ type: 'begin', id: now, from: o.fromMs, to: o.toMs, voices: o.voices, width: o.width, height: o.height }),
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
  load(o) {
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
    sink.begin({ fromMs: first.ms, toMs: shown.endMs, voices: true, width: 1280, height: 720 });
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

post({ type: 'ready' });
