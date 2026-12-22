// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Settings › Browser sources in the phone, tablet and TV apps: web pages in the live stream, put on its wide and its
// upright picture by dragging them there. The desktop's BrowserSourcesPage.qml, SourcePicture.qml, SourceCard.qml and
// SourcePlace.qml with their words, in the app's own pieces; its rules are in js/live/sources.js. Without TikNova's
// group: that program answers only on the computer it runs on. The app runs the pages, says how they go and sends
// small pictures of them (js/live/bridge.js, "browser sources").

import { button, el } from '../dom.js';
import { label, pill, row, segmented, slider, toggle } from '../setparts.js';
import { changedSource, draggedBy, movedSources, newSource, onSpot, onlyMine, pictureSize, placedOn, placedSource, pulledBy, readSources, sizedTo,
  sourceName, sourcesUnder, SPOTS, spotOf, stateLine, titleOf, writeSources, PLACES } from './sources.js';
import { UprightPreview } from './uprightpreview.js';

const KEY = 'sources/list';
const WHERE = ['Wide', 'Upright', 'Both', 'Only me'];
const NO_PAGE = 'That is not the address of a web page.';
const UPRIGHT_WIDTH = 270; // the made-up upright picture is drawn at this width, then scaled

/** The page whose settings are open, '' for none; kept while the page is made anew. */
let chosen = '';
/** What the app says of each page: {id: {state, note, deaf, title}}. */
let told = {};
/** The page that is shown now, or null. */
let shown = null;

/** ctLive.sources: how the pages go. */
export function sourcesTold(all) {
  told = all && typeof all === 'object' ? all : {};
  if (shown) shown.told();
}

/** ctLive.sourceShot: a small picture of a page as it runs (PNG or WebP, see-through where the page is); '' for none. */
export function sourceShot(id, base64, type) {
  if (shown) shown.shot(String(id), base64 ? `data:${type || 'image/png'};base64,${base64}` : '');
}

/** ctLive.streamShot: the stream's own picture (JPEG) while it is live; '' when it is not drawn any more. */
export function streamShot(picture, base64) {
  if (shown) shown.stream(picture === 'upright' ? 'upright' : 'wide', base64 ? `data:image/jpeg;base64,${base64}` : '');
}

/** The answer to {type:'paste', kind:'source'}: what was copied. */
export function sourcePasted(id, text) {
  if (shown) shown.pasted(String(id || ''), String(text || ''));
}

/**
 * @param {{values: function(string): any, set: function(string, any): void, post: function(object): void, bind: function(function(): void): void,
 *   refresh: function(): void, status: function(): object, textField: function, choice: function}} o the settings page's own (settingsapp.js)
 */
export function sourcesPage(o) {
  const { values, set, post, bind } = o;

  // ---------------------------------------------------------------- the list, here at once and with the app soon after

  let seen = String(values(KEY) || '');
  let list = readSources(seen);
  let sending = 0;
  let sent = []; // [text, when]: while one drags, the app's echoes are older than what is here

  function send() {
    clearTimeout(sending);
    sending = 0;
    const text = writeSources(list);
    seen = text;
    sent = sent.filter((s) => Date.now() - s[1] < 1500);
    sent.push([text, Date.now()]);
    set(KEY, text);
  }

  function keep(next, soon) {
    if (next === list) return;
    list = next;
    if (!soon) send();
    else if (!sending) sending = setTimeout(send, 60);
    o.refresh();
  }

  /** The list as the app keeps it, when it was changed elsewhere. */
  function look() {
    const text = String(values(KEY) || '');
    if (text === seen || sending) return;
    if (sent.some((s) => s[0] === text && Date.now() - s[1] < 1500)) return;
    seen = text;
    list = readSources(text);
  }

  const find = (id) => list.find((s) => s.id === id) || null;
  const put = (next, soon) => keep(list.map((s) => (s.id === next.id ? next : s)), soon);
  function change(id, key, value, soon) {
    const s = find(id);
    const next = s && changedSource(s, key, value);
    if (!next) return false;
    if (next !== s) put(next, soon);
    return true;
  }
  function place(id, picture, to) {
    const s = find(id);
    if (s && to) put(placedSource(s, picture, to.x, to.y, to.w), true);
  }
  function choose(id, open = true) {
    chosen = open ? id : '';
    o.refresh();
  }

  const hidden = () => !!o.status().streamerMode;
  /** A field for an address: hidden in streamer mode unless somebody types in it. */
  function addressField(name, onDone) {
    const f = o.textField(name, '', 'https://', onDone);
    f.addEventListener('focus', () => { f.type = 'text'; });
    f.addEventListener('blur', () => { f.type = hidden() ? 'password' : 'text'; });
    f.inputMode = 'url';
    f.setAttribute('autocapitalize', 'off');
    f.setAttribute('autocorrect', 'off');
    return f;
  }

  // ---------------------------------------------------------------- where they are

  const wide = sourcePicture('wide');
  const upright = sourcePicture('upright');
  const pictures = el('div', 'src-pictures');
  const words = el('p', 'set-note src-words');
  pictures.append(wide.el, upright.el, words);

  /** One of the two pictures: the pages lie on it as in the stream, each in a frame (SourcePicture.qml). */
  function sourcePicture(picture) {
    const up = picture === 'upright';
    const full = pictureSize(picture);
    const box = el('div', `src-half ${picture}`);
    const head = el('b', 'src-head');
    const stage = el('div', 'src-picture');
    stage.setAttribute('role', 'group');
    stage.setAttribute('aria-label', up ? 'The upright picture' : 'The wide picture');
    const inside = el('div', 'src-inside');
    let ground = null;
    let phone = null;
    if (up) {
      phone = new UprightPreview({ values, width: UPRIGHT_WIDTH, onMoved: () => {} });
      ground = el('div', 'src-ground');
      ground.inert = true; // its game is dragged on the page Live streaming
      ground.append(phone.el);
    } else {
      ground = el('img', 'src-ground');
      ground.src = 'live/preview/game.jpg';
      ground.alt = '';
    }
    const stream = el('img', 'src-stream');
    stream.alt = '';
    stream.hidden = true;
    const shots = el('div', 'src-shots');
    inside.append(ground, shots, stream);
    const guideX = el('i', 'src-guide x');
    const guideY = el('i', 'src-guide y');
    guideX.hidden = guideY.hidden = true;
    const hand = el('div', 'src-hand');
    hand.tabIndex = -1;
    const grip = el('div', 'src-grip');
    grip.hidden = true;
    const corners = [0, 1, 2, 3].map((i) => {
      const c = el('i', `src-corner c${i}`);
      c.hidden = true;
      return c;
    });
    const frames = el('div', 'src-frames');
    hand.append(grip, frames, ...corners);
    stage.append(inside, guideX, guideY, hand);
    box.append(head, stage);

    const images = new Map(); // id -> <img>
    const unit = () => (stage.clientWidth || 1) / full.w;
    let real = false;

    function draw() {
      const k = unit();
      const width = stage.clientWidth;
      const height = stage.clientHeight;
      if (phone) ground.style.transform = `scale(${width / UPRIGHT_WIDTH})`;
      const there = list.filter((s) => placedOn(s, picture));
      const css = (at) => `left:${at.x * k}px;top:${at.y * k}px;width:${at.w * k}px;height:${at.h * k}px`;

      // The pages themselves, while the stream does not draw this picture
      for (const [id, img] of images) if (!there.some((s) => s.id === id)) { img.remove(); images.delete(id); }
      for (const s of there) {
        const img = images.get(s.id);
        if (!img) continue;
        img.style.cssText = css(s[picture]);
        shots.append(img); // in their order: later ones lie on top
      }

      frames.replaceChildren(...there.map((s) => {
        const at = s[picture];
        const mine = onlyMine(s, picture);
        const f = el('div', `src-frame${mine ? ' mine' : ''}${s.id === chosen ? ' chosen' : ''}`);
        f.style.cssText = css(at);
        if (mine || s.id === chosen) {
          // Whose it is says so without being chosen too: nobody else sees it there
          const t = el('span', '', mine ? `${sourceName(s)} · only for you` : sourceName(s));
          f.append(t);
          requestAnimationFrame(() => {
            const x = at.x * k;
            const y = at.y * k;
            const w = t.offsetWidth;
            t.style.left = `${Math.max(4 - x, Math.min(width - w - 4 - x, (at.w * k - w) / 2))}px`;
            t.style.top = `${y >= 26 ? -26 : Math.max(6, 6 - y)}px`;
            t.style.visibility = 'visible';
          });
        }
        return f;
      }));

      const s = find(chosen);
      const held = !!s && placedOn(s, picture);
      grip.hidden = !held;
      for (const c of corners) c.hidden = !held;
      if (!held) return;
      const at = s[picture];
      grip.style.cssText = css(at);
      // One that covers the picture is made smaller first: until then a finger on it scrolls the page
      grip.classList.toggle('covers', covers(at));
      corners.forEach((c, i) => {
        // Inside where the page goes to the picture's edge, so that it can always be taken
        c.style.left = `${Math.max(0, Math.min(width - 11, (at.x + (i % 2 ? at.w : 0)) * k - 5.5))}px`;
        c.style.top = `${Math.max(0, Math.min(height - 11, (at.y + (i > 1 ? at.h : 0)) * k - 5.5))}px`;
      });
    }
    const covers = (at) => at.x <= 1 && at.y <= 1 && at.x + at.w >= full.w - 1 && at.y + at.h >= full.h - 1;

    // ---- by hand
    let held = null;
    const point = (e) => {
      const r = stage.getBoundingClientRect();
      return { x: e.clientX - r.left, y: e.clientY - r.top };
    };
    function guides(x, y) {
      guideX.hidden = x < 0;
      guideY.hidden = y < 0;
      guideX.style.left = `${Math.round(x * unit())}px`;
      guideY.style.top = `${Math.round(y * unit())}px`;
    }
    hand.addEventListener('pointerdown', (e) => {
      if (e.button > 0) return;
      const touch = e.pointerType === 'touch';
      const p = point(e);
      const k = unit();
      const corner = corners.findIndex((c) => c === e.target);
      const under = sourcesUnder(list, picture, p.x / k, p.y / k);
      // The chosen one stays in hand where it lies under others; a click alone takes the next
      const s = corner >= 0 ? find(chosen) : under.find((x) => x.id === chosen) || under[0];
      held = null;
      if (!s) return;
      const was = s.id === chosen;
      held = { id: s.id, corner, x: p.x, y: p.y, from: { ...s[picture] }, page: s.page, was, moved: false,
        // With a finger the first touch chooses, so that a page can still be scrolled past the pictures
        fixed: touch && corner < 0 && (!was || covers(s[picture])) };
      if (!was) choose(s.id);
      hand.focus({ preventScroll: true });
      if (!held.fixed) {
        hand.setPointerCapture(e.pointerId);
        e.preventDefault();
      }
    });
    hand.addEventListener('pointermove', (e) => {
      if (!held || held.fixed) return;
      const p = point(e);
      if (!held.moved && Math.abs(p.x - held.x) + Math.abs(p.y - held.y) < 4) return;
      held.moved = true;
      const k = unit();
      const dx = (p.x - held.x) / k;
      const dy = (p.y - held.y) / k;
      const to = held.corner < 0 ? draggedBy(held.from, picture, dx, dy, 7 / k) : pulledBy(held.from, held.page, picture, held.corner, dx, dy, 7 / k);
      guides(to.guideX, to.guideY);
      place(held.id, picture, to);
    });
    hand.addEventListener('pointerup', (e) => {
      const h = held;
      held = null;
      guides(-1, -1);
      const p = point(e);
      if (!h || h.moved || !h.was || h.corner >= 0 || Math.abs(p.x - h.x) + Math.abs(p.y - h.y) > 9) return;
      // Clicked once more: the one behind it
      const under = sourcesUnder(list, picture, p.x / unit(), p.y / unit());
      const at = under.findIndex((s) => s.id === h.id);
      if (under.length > 1 && at >= 0) choose(under[(at + 1) % under.length].id);
    });
    hand.addEventListener('pointercancel', () => {
      held = null;
      guides(-1, -1);
    });
    // After a click the arrow keys move it, with Shift by a single unit; a remote has "Place" and the size in each card
    hand.addEventListener('keydown', (e) => {
      const by = { ArrowLeft: [-1, 0], ArrowRight: [1, 0], ArrowUp: [0, -1], ArrowDown: [0, 1] }[e.key];
      const s = find(chosen);
      if (!by || !s || !placedOn(s, picture)) return;
      const step = e.shiftKey ? 1 : 10;
      place(chosen, picture, { x: s[picture].x + by[0] * step, y: s[picture].y + by[1] * step, w: s[picture].w });
      e.preventDefault();
      e.stopPropagation();
    });
    new ResizeObserver(draw).observe(stage);

    return {
      el: box,
      update() {
        const s = o.status();
        const onAir = real && ['live', 'reconnecting'].includes(s.state);
        head.textContent = `${up ? 'Upright' : 'Wide'}${onAir ? ' · live' : ''}`;
        head.classList.toggle('live', onAir);
        if (phone && !real) phone.update();
        draw();
      },
      shot(id, url) {
        const s = find(id);
        let img = images.get(id);
        if (!url || !s || !placedOn(s, picture)) {
          if (img) img.remove();
          images.delete(id);
          return;
        }
        if (!img) {
          img = el('img');
          img.alt = '';
          images.set(id, img);
          img.src = url;
          draw();
        } else {
          img.src = url;
        }
      },
      stream(url) {
        real = !!url;
        stream.hidden = shots.hidden = !real;
        shots.hidden = real;
        if (url) stream.src = url;
        else stream.removeAttribute('src');
      },
      get real() { return real; },
    };
  }

  // ---------------------------------------------------------------- one page

  /** Its place on one picture without dragging: for a remote, and for who wants it exactly in a corner (SourcePlace.qml). */
  function placeRow(id, picture) {
    const spot = o.choice('', SPOTS.map((name, i) => [String(i), name]), '0', (v) => {
      place(id, picture, onSpot(find(id)[picture], picture, Number(v)));
      o.refresh();
    });
    const size = slider('', { min: 5, max: 100, step: 1, width: 170, value: 100, format: (v) => `${Math.round(v)} %` },
      (v) => place(id, picture, sizedTo(find(id)[picture], picture, v)));
    const input = size.querySelector('input');
    const r = row({ title: '', subtitle: 'Or drag it on the picture above.', controls: [spot, size] });
    r.update = (title, s) => {
      const at = s[picture];
      const percent = (at.w / pictureSize(picture).w) * 100;
      r.title_.textContent = title;
      spot.setAttribute('aria-label', title);
      spot.value = String(spotOf(at, picture));
      input.setAttribute('aria-label', `${title}: size`);
      if (document.activeElement === input && Math.abs(Number(input.value) - percent) < 1) return;
      input.max = String(Math.max(100, Math.ceil(percent)));
      size.set(percent);
    };
    return r;
  }

  function sourceCard(id) {
    const get = () => find(id);
    const card = el('section', 'live-place src-card');
    const head = button('live-place-head', '', () => choose(id, chosen !== id));
    const name = el('b');
    const line = el('small');
    const words = el('span', 'live-place-words');
    words.append(name, line);
    head.append(words, el('span', 'live-place-chevron'));
    const quick = segmented('', WHERE, 0, (i) => change(id, 'where', PLACES[i]));
    quick.classList.add('src-quick');
    const on = toggle('', get().on, (v) => change(id, 'on', v));
    const top = el('div', 'live-place-top');
    top.append(head, quick, on);

    let addressNote = '';
    const address = addressField('Address', (v) => {
      addressNote = change(id, 'address', v) ? '' : NO_PAGE;
      o.refresh();
    });
    const addressRow = row({ title: 'Address', controls: [address, pill('ghost', 'Paste', '', () => post({ type: 'paste', id, kind: 'source' }))] });
    card.pasted = (text) => {
      addressNote = change(id, 'address', text) ? '' : 'What you copied is not the address of a web page.';
      o.refresh();
    };
    const nameField = o.textField('Name', '', '', (v) => {
      change(id, 'name', v);
      o.refresh();
    });
    const where = segmented('Shows on', WHERE, 0, (i) => change(id, 'where', PLACES[i]));
    const whereRow = row({ title: 'Shows on', controls: [where] });
    const wideRow = placeRow(id, 'wide');
    const uprightRow = placeRow(id, 'upright');
    const volume = slider('', { min: 0, max: 200, step: 5, width: 190, value: 100, format: (v) => `${Math.round(v)} %` }, (v) => change(id, 'volume', Math.round(v), true));
    const sound = toggle('Its sound', true, (v) => change(id, 'sound', v));
    const soundRow = row({ title: 'Its sound', controls: [volume, sound] });
    const screen = toggle('On my screen too', false, (v) => change(id, 'screen', v));
    const screenRow = row({ title: 'On my screen too', subtitle: 'Over the game while you play, with its sound.', switch: screen });
    const scenes = toggle('Stays during stream scenes', false, (v) => change(id, 'scenes', v));
    const scenesRow = row({ title: 'Stays during stream scenes',
      subtitle: 'Over Starting soon, Be right back and the others too. Off, it is only there with the game.', switch: scenes });
    const sizes = ['width', 'height'].map((key) => {
      const f = o.textField(key === 'width' ? 'Width of the page' : 'Height of the page', '', '', (v) => {
        change(id, key, parseInt(v, 10) || 0);
        o.refresh();
      }, 'number');
      f.inputMode = 'numeric';
      f.classList.add('number', 'src-size');
      return f;
    });
    const sizeRow = row({ title: 'Size of the page',
      subtitle: 'In pixels, as its maker recommends it for OBS. How large it shows, you set above.', controls: sizes });
    const front = button('live-link', 'Further to the front', () => moved(1));
    const back = button('live-link', 'Further back', () => moved(-1));
    const moved = (by) => {
      const from = document.activeElement;
      keep(movedSources(list, id, by));
      // A remote's place stays where it was, also when that way is at its end
      if (from === front || from === back) (from.hidden ? (from === front ? back : front) : from).focus();
    };
    const foot = el('div', 'live-place-foot src-foot');
    const links = el('div', 'src-links');
    links.append(button('live-link', 'Load again', () => post({ type: 'source-reload', id })), front, back);
    foot.append(links, pill('danger', 'Remove page', '', () => {
      const at = list.findIndex((s) => s.id === id);
      keep(list.filter((s) => s.id !== id));
      const next = cards.values().next().value ? [...cards.values()][Math.min(at, cards.size - 1)] : null;
      (next ? next.head : add).focus();
    }));
    const opened = el('div', 'live-place-open');
    opened.append(addressRow, row({ title: 'Name', subtitle: 'Only for you.', controls: [nameField] }), whereRow, wideRow, uprightRow, soundRow, screenRow,
      scenesRow, sizeRow, foot);
    card.append(top, opened);
    card.head = head;

    card.update = () => {
      const s = get();
      if (!s) return;
      const now = told[id] || {};
      const open = chosen === id;
      const called = sourceName(s);
      const state = stateLine(s, now);
      card.classList.toggle('open', open);
      opened.hidden = !open;
      head.setAttribute('aria-expanded', open ? 'true' : 'false');
      name.textContent = called;
      line.textContent = state.text;
      line.className = state.tone;
      quick.hidden = open || !s.on;
      quick.setAttribute('aria-label', `Where ${called} shows`);
      quick.set(PLACES.indexOf(s.where));
      on.checked = s.on;
      on.setAttribute('aria-label', `${called} in your stream`);
      if (!open) return;
      if (document.activeElement !== address) {
        address.value = s.address;
        address.type = hidden() ? 'password' : 'text';
      }
      addressRow.setSubtitle(addressNote || 'Some hold a secret of yours: hidden in streamer mode.');
      if (document.activeElement !== nameField) nameField.value = called;
      where.set(PLACES.indexOf(s.where));
      whereRow.setSubtitle(s.where === 'screen' ? 'Over the game on your own screen, for a chat you want to read, say. Your viewers neither see nor hear it.'
        : s.where === 'upright' ? 'The upright picture goes to phones, as on TikTok.'
          : s.where === 'both' ? 'With a place of its own on each.' : 'The wide picture goes to Twitch and YouTube.');
      wideRow.hidden = s.where === 'upright' && !s.screen;
      if (!wideRow.hidden) wideRow.update(s.where === 'screen' || s.where === 'upright' ? 'Place on your screen' : 'Place on the wide picture', s);
      uprightRow.hidden = s.where !== 'upright' && s.where !== 'both';
      if (!uprightRow.hidden) uprightRow.update('Place on the upright picture', s);
      soundRow.setSubtitle(now.deaf === 'old' ? "This device's web view is too old for it: update Android System WebView in the Play Store."
        : now.deaf === 'speech' ? 'The voice that reads aloud cannot be taken into the stream on this device.'
        : now.deaf ? 'Some of it cannot be taken into the stream: the site it comes from does not allow that.'
          : s.where === 'screen' ? 'Here on this device.' : s.screen ? 'In the stream where it shows, and here.' : 'In the stream where it shows.');
      volume.querySelector('input').setAttribute('aria-label', `How loud ${called} is`);
      if (document.activeElement !== volume.querySelector('input')) volume.set(s.volume);
      volume.setEnabled(s.sound);
      sound.checked = s.sound;
      screenRow.hidden = scenesRow.hidden = s.where === 'screen';
      screen.checked = s.screen;
      scenes.checked = s.scenes;
      sizes.forEach((f, i) => { if (document.activeElement !== f) f.value = String(s.page[i]); });
      const at = list.indexOf(s);
      front.hidden = at >= list.length - 1;
      back.hidden = at <= 0;
    };
    return card;
  }

  // ---------------------------------------------------------------- all of them

  let cards = new Map();
  const holder = el('div', 'live-places');
  let addNote = '';
  const newAddress = addressField('Address of the page', () => {});
  function addPage(text) {
    const s = newSource(list, text);
    if (!s) {
      addNote = list.length >= 40 ? '40 pages are the most.' : NO_PAGE;
      o.refresh();
      return;
    }
    adding(false);
    chosen = s.id;
    keep([...list, s]);
    cards.get(s.id).head.focus();
  }
  const addNow = pill('primary', 'Add', '', () => addPage(newAddress.value));
  newAddress.addEventListener('keydown', (e) => { if (e.key === 'Enter') addPage(newAddress.value); });
  newAddress.addEventListener('input', () => { addNow.disabled = !newAddress.value.trim(); });
  const addRow = row({ title: 'Address of the page', controls: [newAddress, pill('ghost', 'Paste', '', () => post({ type: 'paste', id: '', kind: 'source' })), addNow] });
  const addCard = el('div', 'live-place open src-add');
  addCard.append(addRow);
  addCard.hidden = true;
  const add = pill('ghost', 'Add a page', 'plus', () => {
    adding(addCard.hidden);
    if (!addCard.hidden) newAddress.focus();
  });
  function adding(on) {
    addCard.hidden = !on;
    addNote = '';
    newAddress.value = '';
    addNow.disabled = true;
    add.set('ghost', on ? 'Cancel' : 'Add a page', on ? 'close' : 'plus');
    addRow.setSubtitle('As you would give it to OBS as a browser source.');
  }
  adding(false);

  const yours = el('section', 'set-group');
  yours.append(label('Your pages'), el('p', 'set-note live-note above', 'Any overlay with an address of its own, such as those of StreamElements.'), holder, addCard, add);

  bind(() => {
    look();
    const mine = list.filter((s) => !s.overlay);
    const order = mine.map((s) => s.id).join(' ');
    if (order !== holder.dataset.order) {
      holder.dataset.order = order;
      const next = new Map(mine.map((s) => [s.id, cards.get(s.id) || sourceCard(s.id)]));
      cards = next;
      const had = document.activeElement;
      holder.replaceChildren(...next.values());
      if (had && had !== document.activeElement && had.isConnected) had.focus({ preventScroll: true });
    }
    for (const c of cards.values()) c.update();
    addRow.setSubtitle(addNote || 'As you would give it to OBS as a browser source.');
    words.textContent = !list.length ? 'Nothing on them yet. Add a page below, then drag it to its place.'
      : ['live', 'reconnecting'].includes(o.status().state) ? 'Drag a page to its place, pull a corner to size it. You are live: your viewers see it at once.'
        : 'Drag a page to its place, pull a corner to size it. A page on both pictures has a place on each.';
    wide.update();
    upright.update();
  });

  // ---------------------------------------------------------------- with the app

  const mine = {
    told() {
      // What a page calls itself is kept, so that it is known before it runs again
      const next = list.map((s) => {
        const title = titleOf(s, (told[s.id] || {}).title);
        return title && title !== s.title ? { ...s, title } : s;
      });
      if (next.some((s, i) => s !== list[i])) keep(next, true);
      else o.refresh();
    },
    shot(id, url) {
      wide.shot(id, url);
      upright.shot(id, url);
    },
    stream(picture, url) {
      const p = picture === 'upright' ? upright : wide;
      const was = p.real;
      p.stream(url);
      if (was !== p.real) p.update();
    },
    pasted(id, text) {
      if (!id) addPage(text);
      else if (cards.has(id)) cards.get(id).pasted(text);
    },
  };
  shown = mine;
  const looking = () => { if (shown === mine) post({ type: 'sources-look', on: !document.hidden }); };
  document.addEventListener('visibilitychange', looking);
  looking();

  return {
    title: 'Browser sources',
    text: 'Put web pages into your stream, as in OBS but without it: alerts, goals, chat, games. On the wide picture, the upright one or both, with their sound.',
    parts: [pictures, yours],
    /** Another page is opened. */
    leave() {
      if (sending) send();
      document.removeEventListener('visibilitychange', looking);
      if (shown === mine) shown = null;
      post({ type: 'sources-look', on: false });
    },
  };
}
