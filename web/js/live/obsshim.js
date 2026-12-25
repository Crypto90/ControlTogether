// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Runs first in the frames of the live pages that hold the desktop's own OBS pages
// (gui/res/overlay/scene.js, alerts.js, twitch.js, copied into the app as web/live/obs/): what those
// pages ask the desktop's overlay server for (fetch /scene/data, /alerts/data, /twitch/data,
// /layout?..., feed.js) comes from the page around them (window.parent.ctLiveObs), and
// their own sound (new Audio, the scenes' Web Audio music) stays silent: the stream's sound comes
// through the app. Then it loads the page's own style and scripts, by their place next to this frame.
//
//   <script src="js/live/obsshim.js" data-kind="scene|alerts|twitch" data-css="..." data-js="a.js b.js"></script>
(function () {
  'use strict';
  const me = document.currentScript;
  const kind = me.dataset.kind || '';
  const base = document.baseURI;
  const css = (me.dataset.css || '').split(/\s+/).filter(Boolean).map((u) => new URL(u, base).href);
  const js = (me.dataset.js || '').split(/\s+/).filter(Boolean).map((u) => new URL(u, base).href);
  let hub = null;
  try {
    hub = window.parent && window.parent !== window ? window.parent.ctLiveObs || null : null;
  } catch (e) {
    hub = null;
  }

  const realFetch = window.fetch ? window.fetch.bind(window) : null;
  window.fetch = function (input, init) {
    const url = new URL(typeof input === 'string' ? input : input.url, location.href);
    const path = url.pathname;
    if (path === '/scene/data' || path === '/alerts/data' || path === '/twitch/data') {
      const text = hub ? hub.data(kind) : null;
      return Promise.resolve(new Response(text == null ? '{}' : text, { status: text == null ? 404 : 200,
        headers: { 'Content-Type': 'application/json' } }));
    }
    if (path === '/layout') {
      if (hub) hub.layout(url.search.slice(1));
      return Promise.resolve(new Response(null, { status: 204 }));
    }
    if (path.startsWith('/music/') || path.startsWith('/alerts/sound/')) {
      return Promise.resolve(new Response('', { status: 404 }));
    }
    return realFetch ? realFetch(input, init) : Promise.reject(new Error('no fetch'));
  };

  /** The overlay server's feed (gui/res/overlay/feed.js): the page around sends what changed, and puts the webcams in. */
  window.psrptFeed = function () {
    const handlers = new Map();
    const source = {
      readyState: 1,
      onerror: null,
      addEventListener(type, fn) {
        if (!handlers.has(type)) handlers.set(type, []);
        handlers.get(type).push(fn);
      },
      removeEventListener(type, fn) {
        const list = handlers.get(type) || [];
        const i = list.indexOf(fn);
        if (i >= 0) list.splice(i, 1);
      },
      close() {
        this.readyState = 2;
        if (hub) hub.unsubscribe(kind, emit);
      },
    };
    function emit(type, data) {
      for (const fn of handlers.get(type) || []) {
        try { fn({ type, data }); } catch (e) { console.error('live frame:', e && e.message); }
      }
    }
    if (hub) hub.subscribe(kind, emit);
    return source;
  };

  // The page's own sounds: never from this web view, the app puts them into the stream
  window.Audio = function () {
    return { play: () => Promise.resolve(), pause() {}, load() {}, volume: 1, currentTime: 0 };
  };
  if (kind === 'scene') {
    window.AudioContext = undefined;
    window.webkitAudioContext = undefined;
    // scene.js reads which scene from its address (/scene/<id>): this frame shows the one chosen
    history.replaceState(null, '', '/scene/current' + location.search);
  }

  for (const href of css) {
    const l = document.createElement('link');
    l.rel = 'stylesheet';
    l.href = href;
    document.head.append(l);
  }
  function load() {
    for (const src of js) {
      const s = document.createElement('script');
      s.src = src;
      s.async = false;
      document.body.append(s);
    }
  }
  if (document.readyState === 'loading') document.addEventListener('DOMContentLoaded', load);
  else load();
  if (hub && hub.frameReady) hub.frameReady(kind, window);
})();
