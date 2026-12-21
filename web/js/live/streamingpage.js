// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Settings › Live streaming in the phone, tablet and TV apps: the places the stream goes to, several at once, the
// quality of the wide and the upright picture, the upright picture itself and what goes in. The desktop's
// StreamingPage.qml, LivePlace.qml and UprightPicture.qml with their words, in the app's own pieces.

import { button, el } from '../dom.js';
import { group, label, pill, row, segmented, slider, toggle } from '../setparts.js';
import { KIND_NAMES } from './alerts.js';
import { QUALITIES, UPRIGHT_QUALITIES, ago, changedPlace, keyName, keyProblem, keySaved, mbits, missing, newPlace, readPlaces, uprightDefault, upload,
  wideDefault, writePlaces } from './places.js';
import { tiktokSetup } from './tiktoksetup.js';
import { UprightPreview } from './uprightpreview.js';

const ADD = [['twitch', 'Twitch', 'Wide'], ['youtube', 'YouTube', 'Wide or upright'], ['tiktok', 'TikTok', 'Upright'],
  ['other', 'Another service', 'Kick, your own server']];
const LAYOUTS = [['friends', 'Friends', 'Everybody above, the game below'], ['whole', 'Whole game', 'All of the game, everybody above'],
  ['game', 'Game only', 'The game fills the picture']];
const SERVICE = { twitch: 'Twitch', youtube: 'YouTube', tiktok: 'TikTok' };

/** The place whose settings are open, '' for none; kept while the page is made anew. */
let openPlace = '';
/** What a Paste said last: {id, kind, note}. */
let pasted = null;

/**
 * @param {{values: function(string): any, set: function(string, any): void, post: function(object): void, bind: function(function(): void): void,
 *   refresh: function(): void, status: function(): object, openPage: function(string): void, textField: function, choice: function,
 *   sliderOf: function, switchOf: function}} o the settings page's own (settingsapp.js)
 */
export function streamingPage(o) {
  const { values, set, post, bind } = o;
  const places = () => readPlaces(values);
  const isLive = () => ['connecting', 'live', 'reconnecting'].includes(o.status().state);
  const stateOf = (id) => (isLive() && o.status().places ? o.status().places[id] || null : null);
  const keep = (list) => set('live/places', writePlaces(list));
  const change = (id, key, value) => keep(places().map((p) => (p.id === id ? changedPlace(p, key, value) : p)));
  const saved = (id) => keySaved(values, id);

  // ---------------------------------------------------------------- one place

  function placeCard(id) {
    const place = () => places().find((p) => p.id === id) || { id, service: 'other', name: '', shape: 'wide', server: '', on: false };
    const service = place().service;
    const appName = SERVICE[service] || 'your service';
    const card = el('section', 'live-place');

    const head = button('live-place-head', '', () => {
      openPlace = openPlace === id ? '' : id;
      o.refresh();
    });
    const shape = el('span', 'live-place-shape');
    const name = el('b');
    const line = el('small');
    const words = el('span', 'live-place-words');
    words.append(name, line);
    head.append(shape, words, el('span', 'live-place-chevron'));
    const on = toggle('', place().on, (v) => change(id, 'on', v));
    const top = el('div', 'live-place-top');
    top.append(head, on);

    const nameField = o.textField('Name', place().name, '', (v) => change(id, 'name', v));
    const picture = segmented('Picture', ['Wide', 'Upright'], 0, (i) => change(id, 'shape', i === 1 ? 'upright' : 'wide'));
    const pictureRow = row({ title: 'Picture', controls: [picture] });
    // How to get there, with one Paste for both; the two fields below stay for whoever has them already
    const guide = service === 'tiktok' ? tiktokSetup({ post, paste: () => post({ type: 'paste', id, kind: 'any' }) }) : null;
    const parts = [...(guide ? [guide] : []), row({ title: 'Name', subtitle: 'Only for you.', controls: [nameField] }), pictureRow];

    const url = o.textField('Stream URL', place().server, 'rtmps://', (v) => change(id, 'server', v));
    const urlNote = el('p', 'live-place-note');
    if (service !== 'twitch') {
      // Streamer mode: hidden unless it is being typed (some services put the key in it)
      url.addEventListener('focus', () => { url.type = 'text'; });
      url.addEventListener('blur', () => { url.type = o.status().streamerMode ? 'password' : 'text'; });
      parts.push(row({ title: 'Stream URL', subtitle: service === 'youtube' ? "YouTube's own is filled in. Change it only if YouTube shows you another."
        : `As ${appName} shows it, starting with rtmp:// or rtmps://.`,
      controls: guide ? [url] : [url, pill('ghost', 'Paste', '', () => post({ type: 'paste', id, kind: 'url' }))] }), urlNote);
    }

    let typedNote = '';
    const key = o.textField('Stream key', '', '', (v) => {
      if (!v.trim()) return;
      typedNote = keyProblem(v);
      // While live this place connects with it; the others stay
      if (!typedNote) post({ type: 'secret', name: keyName(id), value: v.trim() });
      key.value = '';
      pasted = null;
      o.refresh();
    }, 'password');
    const paste = pill('ghost', 'Paste', '', () => {
      typedNote = '';
      post({ type: 'paste', id, kind: 'key' });
    });
    const keyRow = row({ title: 'Stream key', controls: guide ? [key] : [key, paste] });
    const keyNote = el('p', 'live-place-note');
    const remove = button('live-link', 'Remove key', () => post({ type: 'secret', name: keyName(id), value: '' }));
    const links = el('div', 'live-place-links');
    links.append(remove);
    if (service === 'twitch' || service === 'youtube') {
      links.append(button('live-link', service === 'twitch' ? 'Open Twitch' : 'Open YouTube Studio', () => post({ type: 'open',
        url: service === 'twitch' ? 'https://dashboard.twitch.tv/settings/stream' : 'https://studio.youtube.com/' })));
    }
    const foot = el('div', 'live-place-foot');
    foot.append(el('p', '', service === 'youtube' ? 'For a wide and an upright stream on YouTube at once, add YouTube twice, each with a key of its own.' : ''),
    pill('danger', 'Remove place', '', () => {
      post({ type: 'secret', name: keyName(id), value: '' });
      keep(places().filter((p) => p.id !== id));
    }));
    parts.push(keyRow, keyNote, links, foot);
    const opened = el('div', 'live-place-open');
    opened.append(...parts);
    card.append(top, opened);

    card.update = () => {
      const p = place();
      const now = stateOf(id);
      const open = openPlace === id;
      const upright = p.shape === 'upright';
      const problem = now && now.state === 'failed' ? now.error || 'Did not work' : missing(p, saved(id));
      card.classList.toggle('open', open);
      opened.hidden = !open;
      head.setAttribute('aria-expanded', open ? 'true' : 'false');
      shape.className = `live-place-shape${upright ? ' upright' : ''}${p.on ? ' on' : ''}`;
      name.textContent = p.name;
      line.textContent = `${upright ? 'Upright' : 'Wide'} · ${now && now.state === 'live' ? `live, ${now.kbps || 0} kbit/s`
        : now && now.state === 'connecting' ? 'connecting…' : now && now.state === 'reconnecting' ? 'connecting again…'
          : problem || (saved(id) ? 'key saved' : 'ready')}`;
      line.className = now && now.state === 'live' ? 'good' : problem && (p.on || now) ? 'wait' : '';
      on.checked = p.on;
      on.setAttribute('aria-label', `Stream to ${p.name}`);
      if (document.activeElement !== nameField) nameField.value = p.name;
      picture.set(upright ? 1 : 0);
      pictureRow.setSubtitle(upright ? 'A layout of its own, for phones. Set it below.' : 'As you see it, for computers and TVs.');
      if (document.activeElement !== url) {
        url.value = p.server;
        url.type = o.status().streamerMode ? 'password' : 'text';
      }
      const store = o.status().keyStore;
      const find = service === 'twitch' ? 'On Twitch: Creator Dashboard → Settings → Stream.' : service === 'youtube' ? 'In YouTube Studio: Create → Go live → Stream.'
        : service === 'tiktok' ? '' : 'If your service gives you one; else leave it empty.';
      const kept = store ? `Kept in ${store}, never in the settings file.` : 'This device has no password store the app can use: the key is kept until the app quits.';
      keyRow.setSubtitle([find, kept, saved(id) ? ago(Number(values(`live/${keyName(id)}_at`)) || 0) : ''].filter(Boolean).join(' '));
      key.placeholder = saved(id) ? '••••••••••••' : 'Paste your stream key';
      paste.set(saved(id) ? 'ghost' : 'primary', 'Paste', '');
      remove.hidden = !saved(id);
      links.hidden = !saved(id) && service !== 'twitch' && service !== 'youtube';
      const said = (kind) => (pasted && pasted.id === id && pasted.kind === kind ? pasted.note : '');
      if (guide) guide.update({ url: !!p.server, key: saved(id), note: said('any') });
      urlNote.textContent = said('url');
      urlNote.hidden = !urlNote.textContent;
      keyNote.textContent = typedNote || said('key');
      keyNote.hidden = !keyNote.textContent;
    };
    return card;
  }

  // ---------------------------------------------------------------- where it goes

  const list = el('div', 'live-places');
  const choices = el('div', 'live-add');
  choices.hidden = true;
  const add = pill('ghost', 'Add a place', 'plus', () => {
    choices.hidden = !choices.hidden;
    add.setAttribute('aria-expanded', choices.hidden ? 'false' : 'true');
    if (!choices.hidden) choices.firstElementChild.focus();
  });
  add.setAttribute('aria-expanded', 'false');
  for (const [service, name, detail] of ADD) {
    const b = button('live-add-one', '', () => {
      const p = newPlace(places(), service, saved);
      choices.hidden = true;
      add.setAttribute('aria-expanded', 'false');
      openPlace = p.id;
      keep([...places(), p]);
    });
    b.append(el('b', '', name), el('small', '', detail));
    choices.append(b);
  }
  const uploads = el('div', 'live-upload');
  const uploadTitle = el('b');
  const uploadLine = el('small');
  uploads.append(uploadTitle, uploadLine);
  const where = el('section', 'set-group');
  where.append(label('Where to'), el('p', 'set-note live-note above', 'Go live streams to every place that is on, at the same time.'), list, add, choices, uploads);
  let shownIds = null;
  let cards = [];
  bind(() => {
    const all = places();
    // Another list of places makes the cards anew; a change in one goes into its card, under one's fingers
    const ids = all.map((p) => `${p.id}/${p.service}`).join(' ');
    if (ids !== shownIds) {
      shownIds = ids;
      cards = all.map((p) => placeCard(p.id));
      list.replaceChildren(...cards);
    }
    for (const c of cards) c.update();
    const several = all.filter((p) => p.on).length > 1;
    const kbps = upload(all, values);
    uploads.hidden = kbps <= 0;
    uploadTitle.textContent = several ? `Together about ${mbits(kbps)} Mbit/s of upload` : `About ${mbits(kbps)} Mbit/s of upload`;
    uploadLine.textContent = `${several ? 'Every place gets a stream of its own from this device. ' : ''}The friends in your room need some too.`;
  });

  // ---------------------------------------------------------------- quality

  const anyWide = () => places().some((p) => p.shape !== 'upright');
  const anyUpright = () => places().some((p) => p.shape === 'upright');
  const wideRows = () => anyWide() || !anyUpright();
  const quality = o.choice('Picture', QUALITIES.map((q) => [q[0], q[1]]), values('live/quality'), (v) => set('live/quality', v));
  const qualityRow = row({ title: 'Picture', subtitle: '720p at 30 frames a second suits most uploads; 1080p and 60 frames need more.', controls: [quality] });
  const uprightQuality = o.choice('Upright picture', UPRIGHT_QUALITIES.map((q) => [q[0], q[1]]), values('live/upright_quality'), (v) => set('live/upright_quality', v));
  const uprightQualityRow = row({ title: 'Upright picture', subtitle: 'Phones show 30 frames a second well; 60 need a strong device beside a game.', controls: [uprightQuality] });
  function bitRate(name, key, byDefault, words) {
    const s = slider(name, { min: 1000, max: 9000, step: 250, width: 190, valueWidth: 86, value: byDefault(values), format: (v) => `${Math.round(v)} kbit/s` },
      (v) => set(key, Math.round(v)));
    const link = button('live-link', 'Default', () => set(key, 0));
    const r = row({ title: name, sub: true, controls: [s, link] });
    r.update = () => {
      const own = Number(values(key)) || 0;
      if (document.activeElement !== s.querySelector('input')) s.set(own > 0 ? own : byDefault(values));
      link.hidden = own <= 0;
      r.setSubtitle(own > 0 ? `Your own choice. ${words[0]}: ${byDefault(values)} kbit/s.` : words[1]);
    };
    return r;
  }
  const wideRate = bitRate('Bit rate', 'live/video_kbps', wideDefault,
    ['What Twitch recommends for this picture', 'What Twitch recommends for this picture. Keep it well below your upload speed.']);
  const uprightRate = bitRate('Bit rate, upright', 'live/upright_kbps', uprightDefault, ['What suits this picture', 'What suits this picture.']);
  const qualityGroup = group('Quality', [qualityRow, wideRate, uprightQualityRow, uprightRate]);
  qualityGroup.append(el('p', 'set-note live-note', 'Changes here apply the next time you go live.'));
  bind(() => {
    quality.value = values('live/quality');
    uprightQuality.value = values('live/upright_quality');
    qualityRow.title_.textContent = anyUpright() ? 'Wide picture' : 'Picture';
    wideRate.classList.toggle('sub', anyUpright());
    qualityRow.hidden = wideRate.hidden = !wideRows();
    uprightQualityRow.hidden = uprightRate.hidden = !anyUpright();
    wideRate.update();
    uprightRate.update();
  });

  // ---------------------------------------------------------------- the upright picture

  const uprightGroup = uprightPicture(o);
  bind(() => { uprightGroup.show(anyUpright()); });

  // ---------------------------------------------------------------- what goes in

  const percent = (v) => `${Math.round(v)} %`;
  const level = (key, name) => o.sliderOf(key, name, { min: 0, max: 200, step: 5, format: percent });
  const display = row({ title: '', subtitle: 'Players, webcams and controllers, as arranged under Overlays.', switch: o.switchOf('live/overlays', 'The display on the game picture') });
  const voicesVolume = row({ title: 'Their volume in the stream', sub: true, controls: [level('live/voices_level', 'Their volume in the stream')] });
  const micVolume = row({ title: 'My volume in the stream', sub: true, controls: [level('live/mic_level', 'My volume in the stream')] });
  bind(() => {
    display.title_.textContent = anyUpright() ? 'The display on the wide picture' : 'The display on the game picture';
    display.hidden = !wideRows();
    voicesVolume.setEnabled(!!values('live/voices'));
    micVolume.setEnabled(!!values('live/own_mic'));
  });
  const inStream = group('In the stream', [display,
    row({ title: 'Game sound', subtitle: 'Whatever the volume on this device.', controls: [level('live/game_level', 'Game sound')] }),
    row({ title: "The others' voices", subtitle: 'As you hear them in the voice chat.', switch: o.switchOf('live/voices', "The others' voices") }),
    voicesVolume,
    row({ title: 'My microphone', subtitle: 'What the others hear of you. Muted is muted in the stream too.', switch: o.switchOf('live/own_mic', 'My microphone') }),
    micVolume,
  ]);
  inStream.append(el('p', 'set-note live-note', 'The stream never shows the stream menu, the chat or invites. Players who asked to be left out of streams are not heard, and appear without name, picture or webcam.'));

  // ---------------------------------------------------------------- while live

  const stop = pill('danger', 'Stop live', '', () => post({ type: 'stoplive' }));
  const go = pill('primary', 'Go live', '', () => post({ type: 'golive' }));
  const nowRow = row({ title: '', controls: [go, stop] });
  const nowGroup = group('Right now', [nowRow]);
  bind(() => {
    const s = o.status();
    nowGroup.hidden = !(isLive() || s.state === 'failed' || s.inSession);
    nowRow.title_.textContent = s.state === 'live' ? `Live on ${s.where || 'your places'}` : isLive() ? 'Going live…' : 'Not live';
    const parts = [];
    if (s.state === 'failed') parts.push(s.error || '');
    else if (isLive()) {
      if (s.encoder) parts.push(`Encoder: ${s.encoder}`);
      parts.push(`${s.kbps || 0} kbit/s out`, `${s.dropped || 0} pictures left out`);
      if (s.reconnects > 0) parts.push(s.reconnects === 1 ? 'connected again once' : `connected again ${s.reconnects} times`);
    }
    nowRow.setSubtitle(parts.join(' · '));
    stop.hidden = !isLive();
    stop.set('danger', places().filter((p) => p.on).length > 1 ? 'Stop all' : 'Stop live', '');
    go.hidden = isLive() || !s.inSession;
  });

  return {
    title: 'Live streaming',
    text: 'Stream what you see and hear, straight from this device and without OBS, to one place or several at once. Host and guests each go live on their own; everybody in the session sees who is live.',
    parts: [where, qualityGroup, uprightGroup, inStream, nowGroup],
  };
}

/** The app's answer to {type:'paste'}: what was wrong with it, '' for nothing. */
export function pasteAnswered(id, kind, note) {
  pasted = { id: String(id || ''), kind: String(kind || ''), note: String(note || '') };
}

// ------------------------------------------------------------------ the upright picture (UprightPicture.qml)

/** The alerts that show on the upright picture, by name (chosen on the Alerts page, for each kind). */
export const uprightAlerts = (values) => KIND_NAMES.filter((k) => values(`alerts/${k.id}_on`) && ['upright', 'both'].includes(values(`alerts/${k.id}_where`)))
  .map((k) => k.name);

/** Said in one line: none, up to three by name, or the first two and how many more. */
export function uprightAlertsLine(names) {
  if (!names.length) return 'None shows here, they are on the wide picture. Each kind has its choice under Alerts.';
  if (names.length > 3) return `${names.slice(0, 2).join(', ')} and ${names.length - 2} more show here, at the top of the game.`;
  return `${names.join(', ')}: shown here, at the top of the game.`;
}

function uprightPicture(o) {
  const { values, set, bind } = o;
  const g = el('section', 'set-group');
  const inside = el('div', 'upright-settings');
  g.append(label('The upright picture'), el('p', 'set-note live-note above',
    'What people see on TikTok and other phone streams. The wide stream stays as it is, and both show your stream scenes at the same moment.'), inside);
  let phone = null;

  function build() {
    phone = new UprightPreview({ values, width: 250, onMoved: (x, y) => {
      set('live/upright_x', x);
      set('live/upright_y', y);
    } });
    const under = el('p', 'set-note live-note');
    const left = el('div', 'upright-phone');
    left.append(phone.el, under);

    const layouts = el('div', 'upright-layouts');
    layouts.setAttribute('role', 'radiogroup');
    layouts.setAttribute('aria-label', 'Layout');
    const cards = LAYOUTS.map(([id, name, line]) => {
      const b = button('upright-layout', '', () => set('live/upright_layout', id));
      b.setAttribute('role', 'radio');
      b.dataset.layout = id;
      b.append(new UprightPreview({ values, width: 62, only: id }).el, el('b', '', name), el('small', '', line));
      return b;
    });
    layouts.append(...cards);

    const part = o.sliderOf('live/upright_x', 'Which part of the game', { min: 0, max: 100, step: 1, width: 150, valueWidth: 0, format: () => '' });
    const partRow = row({ title: 'Which part of the game', subtitle: 'Left or right. Only a part of a wide game fits.', controls: [part] });
    const closeRow = row({ title: 'How close', controls: [o.sliderOf('live/upright_zoom', 'How close', { min: 100, max: 200, step: 5, width: 160, format: (v) => `${Math.round(v)} %` })] });
    const webcams = row({ title: 'Webcams', subtitle: "Everybody's, without who asked to be left out of streams. A picture for who has none.",
      switch: o.switchOf('live/upright_webcams', 'Webcams') });
    const controllers = row({ title: 'Controllers', subtitle: 'With every press.', switch: o.switchOf('live/upright_controllers', 'Controllers') });
    const alertsRow = row({ title: 'Alerts', controls: [pill('ghost', 'Alerts', '', () => o.openPage('alerts'))] });
    const options = group('', [partRow, closeRow, webcams, controllers,
      row({ title: 'Viewer queue', subtitle: 'How to get in line, while your queue is on.', switch: o.switchOf('live/upright_queue', 'Viewer queue') }),
      row({ title: "Keep clear of the apps' buttons", subtitle: 'Faces, alerts and the queue stay out of the shaded parts.',
        switch: o.switchOf('live/upright_clear', "Keep clear of the apps' buttons") }),
      alertsRow]);
    const right = el('div', 'upright-options');
    right.append(layouts, options);
    inside.append(left, right);
    bind(() => {
      const layout = values('live/upright_layout') || 'friends';
      for (const b of cards) {
        b.classList.toggle('chosen', b.dataset.layout === layout);
        b.setAttribute('aria-checked', b.dataset.layout === layout ? 'true' : 'false');
      }
      phone.update();
      under.textContent = `${phone.draggable ? 'Drag the game to choose the part that shows. ' : ''}Shaded: about where these apps put their name, chat and buttons.`;
      partRow.hidden = closeRow.hidden = layout === 'whole';
      webcams.hidden = controllers.hidden = layout === 'game';
      alertsRow.setSubtitle(uprightAlertsLine(uprightAlerts(values)));
    });
  }

  /** Made once a place takes it: until then nothing of it is loaded. */
  g.show = (on) => {
    g.hidden = !on;
    if (on && !phone) build();
  };
  return g;
}
