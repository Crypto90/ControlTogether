// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// This week's look in the phone, tablet and TV apps (looknotice.html), as the desktop app has it:
// what LiveScenes does without its page (the project's list 20 seconds after the start and every
// 6 hours, a new day checked every hour, a supporter's new looks installed by themselves, never
// during a session) and WeeklyLookNotice.qml, once per look: its picture in the look's own light,
// its controller skin standing in front of it and playing by itself, a line, and See it, Install,
// Ready to use or Not now. Return answers, Escape is Not now.
//
// The app keeps this page loaded and hidden, and lays it over the start screen only while the
// notice may show (never during a session, over another question, the intro or another page):
//   page -> app  {type:'ready', page:'notice'}, {type:'set', key, value} (as the live pages),
//                {type:'look-call', ...} (js/live/bridge.js), {type:'look-notice-want', id} ("" none),
//                {type:'look-notice-close'}, {type:'look-see'} (Settings › Stream scenes at Look),
//                {type:'look-week', id, name, accent, noticed, preview, skin} (this week's look for the
//                start screen's "New this week", id "" for none; as the desktop's Main.qml weeklyLook and
//                WeekBanner.qml): preview true once its picture is kept by the app (/look/-preview/<id>),
//                skin its controller skin at rest as a PNG (base64, clear background), "" without
//   app -> page  ctLive.settings(all), ctLive.lookDone(id, result), ctLive.lookNoticeOpen(),
//                ctLive.lookWeekOpen() (its window at any time, from "New this week")

import { on, post } from './live/bridge.js';
import { LiveSettings } from './live/store.js';
import { LookStore, lookCall } from './live/lookstore.js';
import { lighter } from './live/lookcards.js';
import { el, button } from './dom.js';
import { demoPad, shapeOfKind } from './padshapes.js';
import { SkinPadView } from './skinpad.js';
import { readSkinBody } from './skinrender.js';
import { padCanvas } from './padcanvas.js';

const settings = new LiveSettings();
const values = settings.get;
let ready = false;
let dialog = null;

/** This week's look: the newest of the project's looks out within the last 7 days, or null. */
function weekLook() {
  return store.store().find((l) => l.isNew) || null;
}

let weekSent = '';
/**
 * This week's look's controller skin at rest, drawn once per look (padcanvas.js, as the friends list's):
 * a small picture for the banner, kept in memory (the app neither writes it to a file); a preview shows,
 * it never grants (docs/stream-scenes.md "The look's set on a stage").
 */
const weekSkins = new Map();
async function weekSkin(id) {
  if (weekSkins.has(id)) return weekSkins.get(id);
  let png = '';
  try {
    const found = await lookSkin(id);
    const s = found ? store.skins.find((k) => k.family === 'look' && k.look === id) : null;
    const canvas = found && s ? await padCanvas({ kind: 'skin', id: s.id, shape: await padShape() }, 180, { skin: found.skin }) : null;
    if (canvas) {
      const url = canvas.toDataURL('image/png');
      png = url.slice(url.indexOf(',') + 1);
    }
  } catch (e) {
    png = '';
  }
  weekSkins.set(id, png);
  return png;
}

/**
 * The start screen's "New this week": what it shows, said again only when it changed. Its picture
 * is fetched for the app's cache first, its skin drawn, so that the banner has them at once.
 */
async function tellWeek() {
  const w = weekLook();
  if (w && w.preview) await store.preview(w);
  const skin = w ? await weekSkin(w.id) : '';
  const msg = w ? { type: 'look-week', id: w.id, name: w.name || '', accent: w.accent || '', noticed: !!w.noticed, preview: !!w.preview }
    : { type: 'look-week', id: '', name: '', accent: '', noticed: true, preview: false };
  const key = JSON.stringify(msg) + skin.length;
  if (key === weekSent) return;
  weekSent = key;
  post(Object.assign(msg, { skin }));
}

const store = new LookStore({
  values, set: settings.set, brain: true,
  onChange: () => {
    if (dialog) dialog.refresh();
    tellWeek();
  },
  // The notice waits for the start screen: the app says when it may show (lookNoticeOpen)
  onNotice: (n) => post({ type: 'look-notice-want', id: n ? n.id : '' }),
});

function bytes(base64) {
  const text = atob(base64 || '');
  const out = new Uint8Array(text.length);
  for (let i = 0; i < text.length; i++) out[i] = text.charCodeAt(i);
  return out;
}

/** The controller the skin stands on: the shape chosen under Controller skins, else the one held (a DualSense first), else the PS5's. */
async function padShape() {
  const r = await lookCall('shape', {}, 5000);
  if (r && ['ds', 'ds4', 'xb'].includes(r.shape)) return r.shape;
  const kinds = r && Array.isArray(r.held) ? r.held.map((k) => Number(k) || 3) : [];
  const held = kinds.includes(1) ? 1 : kinds.length ? kinds[0] : 0;
  return held ? shapeOfKind(held) : 'ds';
}

/** The look's own controller skin (family "look", look = its id), read from its file, or null. */
async function lookSkin(id) {
  const s = store.skins.find((k) => k.family === 'look' && k.look === id);
  if (!s) return null;
  const f = await lookCall('skinFile', { id: s.id, version: s.version }, 60000);
  const read = f && f.ok ? await readSkinBody(bytes(f.data)) : null;
  return read && read.skin ? { name: s.name, skin: read.skin } : null;
}

function rgba(hex, alpha) {
  const c = /^#[0-9a-f]{6}$/i.test(hex || '') ? hex : '#8c52ff';
  const v = (i) => parseInt(c.slice(1 + 2 * i, 3 + 2 * i), 16);
  return `rgba(${v(0)}, ${v(1)}, ${v(2)}, ${alpha})`;
}

/** The notice for `look` (store.notice), in the app's question card. */
async function open(look) {
  const supporter = () => store.supporter;
  const accent = look.accent || '#00f2ff';
  const d = el('dialog', 'dialog modal-card look-notice s-medium');
  d.style.setProperty('--glow', rgba(accent, 0.3));
  d.style.setProperty('--kicker', lighter(accent));
  d.setAttribute('aria-labelledby', 'notice-title');
  d.setAttribute('aria-describedby', 'notice-text');

  const badge = el('div', 'modal-badge app');
  const logo = el('img', '');
  logo.src = 'img/logo.svg';
  logo.alt = '';
  badge.append(logo);
  const titles = el('div', 'modal-titles');
  const h = el('h2', '', look.name || '');
  h.id = 'notice-title';
  titles.append(el('div', 'modal-kicker', 'New look this week'), h);
  const head = el('div', 'modal-head');
  head.append(badge, titles);

  // Its picture, as the list shows it, with round corners, and its controller skin in front of it
  const art = el('div', 'notice-art');
  const pic = el('div', 'notice-picture');
  pic.style.setProperty('--accent', accent);
  if (look.preview) {
    store.preview({ id: look.id, preview: true, version: look.version }).then(() => {
      const img = el('img', '');
      img.alt = '';
      img.hidden = true;
      img.addEventListener('load', () => { img.hidden = false; });
      img.src = look.previewUrl;
      pic.append(img);
    });
  }
  art.append(pic);
  const text = el('p', '');
  text.id = 'notice-text';
  const body = el('div', 'modal-body');
  body.append(art, text);

  let skin = null;
  let view = null;
  let frame = 0;
  let last = 0;
  const animate = (t) => {
    frame = requestAnimationFrame(animate);
    if (!view || t - last < 33) return;
    last = t;
    const p = demoPad(t / 1000);
    view.update({ buttons: p.b, l2: p.l2, r2: p.r2, lx: p.lx, ly: p.ly, rx: p.rx, ry: p.ry });
  };

  const no = button('modal-btn secondary', 'Not now', () => d.close('no'));
  const yes = button('modal-btn primary', '', () => {
    const s = store.store().find((l) => l.id === look.id) || {};
    if (supporter() && !s.installed) store.addStoreLook(look.id);
    else d.close('yes');
  });
  const foot = el('div', 'modal-foot');
  foot.append(no, yes);
  d.append(head, body, foot);

  const refresh = () => {
    const s = store.store().find((l) => l.id === look.id) || {};
    const install = supporter() && !s.installed;
    yes.textContent = s.busy ? 'Installing…' : install ? 'Install' : supporter() ? 'Ready to use' : 'See it';
    yes.disabled = !!s.busy;
    const named = skin ? skin.name : '';
    text.textContent = (supporter()
      ? (named ? `Included for you as a supporter, with its controller skin “${named}”.` : 'Included for you as a supporter.')
      : (named ? `Scenes, alerts and music of its own for your stream, and a controller skin of its own: “${named}”.`
        : 'Scenes, alerts and music of its own for your stream.'))
      + (look.hint ? ` Next ${look.weekday || ''}: “${look.hint}”` : '');
  };
  dialog = { refresh };
  refresh();

  d.addEventListener('keydown', (e) => {
    e.stopPropagation();
    if (e.key === 'Enter' && document.activeElement !== no) {
      e.preventDefault();
      yes.click();
    }
  });
  d.addEventListener('cancel', (e) => {
    // Escape is Not now
    e.preventDefault();
    d.close('no');
  });
  d.addEventListener('close', () => {
    cancelAnimationFrame(frame);
    dialog = null;
    d.remove();
    if (d.returnValue === 'yes') post({ type: 'look-see' });
    post({ type: 'look-notice-close' });
  });
  document.body.append(d);
  d.showModal();
  yes.focus();

  // The skin made for it, standing on the picture's lower edge, playing by itself
  const [found, shape] = await Promise.all([lookSkin(look.id), padShape()]);
  if (found && d.open) {
    skin = found;
    view = new SkinPadView(found.skin, shape, 0.25);
    view.el.classList.add('notice-skin');
    art.classList.add('with-skin');
    art.append(view.el);
    frame = requestAnimationFrame(animate);
    refresh();
  }
}

// ------------------------------------------------------------------ from the app

on('settings', (all) => {
  settings.load(all);
  if (ready) return;
  ready = true;
  // The project's list shortly after the start, then every 6 hours (LiveScenes' store timer)
  setTimeout(() => {
    store.refreshDue();
    setInterval(() => store.refreshDue(), 6 * 60 * 60 * 1000);
  }, 20 * 1000);
  // Every hour: the key may have run out, and a new day changes what is new
  setInterval(() => {
    store.refresh();
    store.checkDay();
  }, 60 * 60 * 1000);
  // What waits for the end of a session
  setInterval(() => store.sessionCheck(), 60 * 1000);
  store.refresh();
});

settings.onChange((keys) => {
  if (!ready) return;
  if (keys.includes('looks/tell_me') || keys.includes('looks/auto_install')) store.weeklySettingsChanged();
  else if (dialog) dialog.refresh();
  if (keys.includes('looks/noticed')) tellWeek();
});

// "New this week" on the start screen: this week's look's window at any time, then not again by itself
on('lookWeekOpen', () => {
  const w = weekLook();
  if (dialog) return;
  // Nothing to show after all (the list changed meanwhile): the app takes its layer away again
  if (!w) {
    post({ type: 'look-notice-close' });
    return;
  }
  const next = store.next() || {};
  store.noticeShown(w.id);
  tellWeek();
  open({ id: w.id, name: w.name, previewUrl: w.previewUrl, preview: w.preview, version: w.version,
    accent: w.accent, hint: next.hint || '', weekday: next.weekday || '' });
});

on('lookNoticeOpen', () => {
  const look = store.notice;
  if (!look || dialog) return;
  store.noticeShown(look.id);
  tellWeek();
  open(look);
});

post({ type: 'ready', page: 'notice' });
