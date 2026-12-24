// What the overlay's pages get from the app while they are open: one connection each, a WebSocket, for the
// players, the alerts, the webcams and the voices together. A browser opens only six ordinary connections at a
// time to one address, for all of its pages together (every source in OBS); those are for what the pages load.
//
//   const feed = window.psrptFeed('scene=1');         // or 'alerts=1', or '' for the overlay
//   feed.addEventListener('scene', (e) => e.data);    // JSON text, whenever something changed
//   feed.onerror = () => {};                          // the app is gone; the page looks for it again by itself
//   feed.cam(img, slot);                              // that player's webcam in this <img> from now on, null: none
//   feed.voice((bytes) => {});                        // what the players say, from now on, null: silent
//
// Comes before the page's own script. In the apps for phones js/live/obsshim.js stands in for it.
(function () {
  'use strict';

  const VOICE = 1, CAM = 2; // the first byte of what is not text (OverlayServer), the second a webcam's player

  window.psrptFeed = function (query) {
    const handlers = new Map(); // event -> [function]
    const cams = new Map();     // slot -> { imgs, url, at }
    let hear = null;
    let socket = null;
    let told = null;            // what the app knows of this page's wishes
    let telling = false;

    function say(what) {
      if (socket.readyState === 1) socket.send(what);
    }

    function wishes() {
      if (telling) return;
      telling = true;
      queueMicrotask(function () {
        telling = false;
        const what = JSON.stringify({ voice: !!hear, cams: Array.from(cams.keys()) });
        if (what === told || socket.readyState !== 1) return;
        told = what;
        say(what);
      });
    }

    function drop(slot) {
      URL.revokeObjectURL(cams.get(slot).url);
      cams.delete(slot);
      wishes();
    }

    function picture(slot, jpeg) {
      const cam = cams.get(slot);
      if (!cam) return;
      // A page that is drawn anew leaves its old pictures behind
      cam.imgs.forEach(function (img) { if (!img.isConnected) cam.imgs.delete(img); });
      if (!cam.imgs.size) {
        drop(slot);
        return;
      }
      const before = cam.url;
      cam.url = URL.createObjectURL(new Blob([jpeg], { type: 'image/jpeg' }));
      cam.at = performance.now();
      // The app sends the next one when this one is there
      let seen = false;
      const shown = function () {
        if (!seen) say(JSON.stringify({ seen: slot }));
        seen = true;
      };
      cam.imgs.forEach(function (img) {
        img.onload = img.onerror = shown;
        img.src = cam.url;
      });
      URL.revokeObjectURL(before);
    }

    function receive(event) {
      if (typeof event.data !== 'string') {
        const bytes = new Uint8Array(event.data);
        if (bytes[0] === VOICE && hear) hear(bytes.subarray(2));
        else if (bytes[0] === CAM) picture(bytes[1], bytes.subarray(2));
        return;
      }
      // Its name, a line's end, the JSON
      const end = event.data.indexOf('\n');
      const type = event.data.slice(0, end);
      const data = event.data.slice(end + 1);
      // The app sees by the answer how far behind this page is, and sends no more than it takes
      if (type === 'there') say('{"there":true}');
      (handlers.get(type) || []).forEach(function (fn) { fn({ data: data }); });
    }

    function connect() {
      socket = new WebSocket('ws://' + location.host + '/feed?' + query);
      socket.binaryType = 'arraybuffer';
      told = null;
      socket.onopen = wishes;
      socket.onmessage = receive;
      socket.onclose = function () {
        if (feed.onerror) feed.onerror();
        setTimeout(connect, 2000);
      };
    }

    const feed = {
      onerror: null,
      addEventListener: function (type, fn) {
        if (!handlers.has(type)) handlers.set(type, []);
        handlers.get(type).push(fn);
      },
      cam: function (img, slot) {
        cams.forEach(function (cam, other) {
          if (other !== slot && cam.imgs.delete(img) && !cam.imgs.size) drop(other);
        });
        if (slot === null) {
          img.removeAttribute('src');
          return;
        }
        const cam = cams.get(slot) || { imgs: new Set(), url: '', at: 0 };
        cams.set(slot, cam);
        cam.imgs.add(img);
        // Drawn anew while the webcam runs: its last picture until the next
        if (cam.url && performance.now() - cam.at < 1000) img.src = cam.url;
        wishes();
      },
      voice: function (fn) {
        hear = fn;
        wishes();
      },
    };
    connect();
    return feed;
  };
})();
