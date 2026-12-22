// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The places a live stream goes to in the phone, tablet and TV apps, several at once: the desktop's rules
// (gui/src/livecontroller.cpp) for the list the app keeps as "live/places". The keys are not here: the app has them
// in the system's store, and "live/stream-key-<id>_saved" says that there is one.

export const YOUTUBE_SERVER = 'rtmps://a.rtmps.youtube.com/live2';
const AUDIO_KBPS = 160;

export const QUALITIES = [['720p30', '720p, 30 frames a second', 3000], ['720p60', '720p, 60 frames a second', 4500],
  ['1080p30', '1080p, 30 frames a second', 4500], ['1080p60', '1080p, 60 frames a second', 6000]];
export const UPRIGHT_QUALITIES = [['720p30', '720 × 1280, 30 frames a second', 2500], ['1080p30', '1080 × 1920, 30 frames a second', 4000],
  ['1080p60', '1080 × 1920, 60 frames a second', 6000]];

const find = (list, id, fallback) => list.find((q) => q[0] === id) || list.find((q) => q[0] === fallback);
/** What suits the chosen picture, kbit/s: for the wide one what Twitch recommends. */
export const wideDefault = (values) => find(QUALITIES, values('live/quality'), '720p30')[2];
export const uprightDefault = (values) => find(UPRIGHT_QUALITIES, values('live/upright_quality'), '1080p30')[2];

const SERVICES = ['twitch', 'youtube', 'tiktok', 'other'];
const word = (v) => (typeof v === 'string' ? v : '');
const host = (server) => (/^rtmps?:\/\/([^/:?#]+)/i.exec(server) || ['', ''])[1];

/** The places as kept; before the first time: the one place of 1.4.2 and earlier. */
export function readPlaces(values) {
  const saved = word(values('live/places'));
  if (saved) {
    let list;
    try { list = JSON.parse(saved); } catch (e) { list = []; }
    const out = [];
    for (const o of Array.isArray(list) ? list : []) {
      if (!o || typeof o.id !== 'string' || !/^[A-Za-z0-9_-]{1,40}$/.test(o.id) || out.some((p) => p.id === o.id)) continue;
      out.push({ id: o.id, service: SERVICES.includes(o.service) ? o.service : 'other', name: word(o.name), shape: o.shape === 'upright' ? 'upright' : 'wide',
        server: word(o.server), on: o.on === true });
    }
    return out;
  }
  const custom = values('live/service') === 'custom';
  const server = word(values('live/server')).trim();
  const out = [{ id: 'twitch', service: 'twitch', name: 'Twitch', shape: 'wide', server: '', on: !custom }];
  if (custom || server) out.push({ id: 'custom', service: 'other', name: host(server) || 'My service', shape: 'wide', server, on: custom });
  return out;
}

export const writePlaces = (places) => JSON.stringify(places.map((p) => ({ id: p.id, service: p.service, name: p.name, shape: p.shape, server: p.server, on: p.on })));

export const keyName = (id) => `stream-key-${id}`;
export const keySaved = (values, id) => !!values(`live/${keyName(id)}_saved`);

/** What a place still needs before it can go live, '' for nothing. */
export function missing(place, saved) {
  if (place.service !== 'twitch') {
    const server = place.server.trim() || (place.service === 'youtube' ? YOUTUBE_SERVER : '');
    if (!server) return 'Needs its stream URL';
    if (!/^rtmps?:\/\//i.test(server)) return 'Its stream URL must start with rtmp:// or rtmps://';
  }
  // Another service may have the key in its address, or none
  return place.service !== 'other' && !saved ? 'Needs its stream key' : '';
}

/** A new place of that service, on once it has what it needs; `taken`: an id had a key before (another account's). */
export function newPlace(places, service, taken = () => false, random = () => Math.random().toString(16).slice(2, 14)) {
  const known = service !== 'other' && SERVICES.includes(service);
  const base = { twitch: 'Twitch', youtube: 'YouTube', tiktok: 'TikTok' }[service] || 'My service';
  let name = base;
  for (let n = 2; places.some((p) => p.name === name); n++) name = `${base} ${n}`;
  const free = known && !places.some((p) => p.id === service) && !taken(service);
  return { id: free ? service : random(), service: known ? service : 'other', name, shape: service === 'tiktok' ? 'upright' : 'wide', server: '', on: true };
}

/** "Twitch, YouTube and TikTok": every place that is on. */
export function whereTo(places) {
  const names = places.filter((p) => p.on).map((p) => p.name);
  return names.length < 2 ? names[0] || '' : `${names.slice(0, -1).join(', ')} and ${names[names.length - 1]}`;
}

/** All of it together, kbit/s. */
export function upload(places, values) {
  const own = (key, fallback) => (Number(values(key)) > 0 ? Number(values(key)) : fallback);
  return places.filter((p) => p.on).reduce((sum, p) => sum + AUDIO_KBPS
    + (p.shape === 'upright' ? own('live/upright_kbps', uprightDefault(values)) : own('live/video_kbps', wideDefault(values))), 0);
}

/** 6000 -> "6", 4500 -> "4.5": kbit/s as Mbit/s, for reading. */
export const mbits = (kbps) => (Math.round(kbps / 100) / 10).toLocaleString('en', { maximumFractionDigits: 1 });

/** When a key was pasted. */
export function ago(ms, now = Date.now()) {
  if (!(ms > 0)) return '';
  const minutes = Math.floor((now - ms) / 60000);
  if (minutes < 1) return 'Pasted just now.';
  if (minutes < 60) return minutes === 1 ? 'Pasted a minute ago.' : `Pasted ${minutes} minutes ago.`;
  const hours = Math.floor(minutes / 60);
  if (hours < 48) return hours === 1 ? 'Pasted an hour ago.' : `Pasted ${hours} hours ago.`;
  return `Pasted ${Math.floor(hours / 24)} days ago.`;
}

// ---- what was copied (shared)
/** {url, key}, "" where it is not in there: a stream URL and one other word beside it at most. */
export function copied(text) {
  const words = String(text || '').trim().split(/\s+/).filter((w) => w.length > 0);
  const urls = words.filter((w) => /^rtmps?:\/\/\S+$/i.test(w));
  const others = words.filter((w) => !/^[a-z]+:\/\//i.test(w));
  const key = others.length === 1 && urls.length + 1 === words.length && others[0].length <= 300 ? others[0] : '';
  return { url: urls.length === 1 ? urls[0] : '', key: key };
}
// ---- what was copied (shared) end

/** What is wrong with a copied or typed stream key, '' for nothing (LiveKeyPaste.qml). */
export function keyProblem(text) {
  const got = String(text || '').trim();
  if (!got) return 'Nothing is copied yet.';
  if (/^rtmps?:\/\//i.test(got)) return 'That is a stream URL. The key is the other one.';
  // One word and no address: anything else is no key
  return copied(got).key === got ? '' : 'What you copied does not look like a stream key.';
}

/** A place with one thing changed, held to what a place may be (LiveController::setPlace). */
export function changedPlace(place, key, value) {
  const p = { ...place };
  if (key === 'name') p.name = word(value).trim().slice(0, 40) || place.name;
  else if (key === 'server') p.server = word(value).trim();
  else if (key === 'shape') p.shape = value === 'upright' ? 'upright' : 'wide';
  else if (key === 'on') p.on = !!value;
  return p;
}
