// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The sound of a browser source (docs/live-streaming.md, "Browser sources"): a web page the streamer puts into the
// stream, such as TikTok alerts. No web engine hands an app the sound of a page, so this script, put into every frame
// of it before its own scripts run, listens inside: whatever the page would play through its speakers (Web Audio,
// <audio>, <video>, new Audio()) passes a tap here instead, and goes to the app in small pieces of 16 bit stereo.
// The app puts them into the stream and, if the streamer wants to hear the page, plays them itself; the page's own
// way to the speakers stays silent, so nothing is heard twice.
//
// One file for every engine: Qt WebEngine (macOS, Linux), WebView2 (Windows), WKWebView and Android's WebView. It is
// a plain script, not a module, and changes nothing a page can see but where its sound ends.
//
// What the app gets, one string each:
//   ctpage1|s|<tap>|<rate>|<frames>|<base64 of interleaved little endian int16>   sound; pieces of different taps
//                                                                                  play at the same time
//   ctpage1|d|<why>                                                                a sound that cannot be had: "site",
//                                                                                  its site does not allow it, or (on a
//                                                                                  phone) "speech", the system's voice
(function () {
  'use strict';
  if (window.__ctPageSound || !window.AudioNode)
    return;
  Object.defineProperty(window, '__ctPageSound', { value: 1 });

  var MARK = 'ctpage1|';
  var CHUNK = 2048;          // frames in one piece, 43 ms at 48 kHz
  var QUIET = 6;             // pieces of silence still sent after a sound, then none until the next
  var log = console.debug.bind(console);
  var top = window.top;
  var here = window === top;
  // The desktop's web engines are silent as a whole. Those of the phones cannot be: there what the app cannot have
  // must not come out of the device by itself either
  var apple = window.webkit && window.webkit.messageHandlers && window.webkit.messageHandlers.ctpage;
  var phone = !!apple || !!(window.ctpage && window.ctpage.postMessage);

  // ---- to the app
  function send(text) {
    try {
      if (!here)
        top.postMessage(text, '*');
      else if (window.chrome && window.chrome.webview)
        window.chrome.webview.postMessage(text);
      else if (apple)
        apple.postMessage(text);
      else if (window.ctpage && window.ctpage.postMessage)
        window.ctpage.postMessage(text);
      else
        log(text);
    } catch (e) { /* the page is going away */ }
  }
  // The frames inside hand theirs to the page itself; the page's own scripts never see it
  if (here) {
    window.addEventListener('message', function (event) {
      if (typeof event.data !== 'string' || event.data.lastIndexOf(MARK, 0) !== 0)
        return;
      event.stopImmediatePropagation();
      send(event.data);
    }, true);
  }

  var told = {};
  function deaf(why) {
    if (told[why])
      return;
    told[why] = true;
    send(MARK + 'd|' + why);
  }

  function base64(bytes) {
    var text = '';
    for (var i = 0; i < bytes.length; i += 8192)
      text += String.fromCharCode.apply(null, bytes.subarray(i, i + 8192));
    return btoa(text);
  }

  /** One piece: two arrays of floats. */
  function piece(id, rate, left, right) {
    var n = left.length;
    var out = new Int16Array(n * 2);
    for (var i = 0; i < n; i++) {
      out[i * 2] = Math.max(-1, Math.min(1, left[i])) * 32767;
      out[i * 2 + 1] = Math.max(-1, Math.min(1, right[i])) * 32767;
    }
    send(MARK + 's|' + id + '|' + rate + '|' + n + '|' + base64(new Uint8Array(out.buffer)));
  }

  // ---- the tap: one for each AudioContext, in place of its way to the speakers
  var connect = AudioNode.prototype.connect;
  var disconnect = AudioNode.prototype.disconnect;
  var Offline = window.OfflineAudioContext || window.webkitOfflineAudioContext;
  var taps = new WeakMap();
  var family = Math.random().toString(36).slice(2, 8);      // this frame's, so that no two frames share a number
  var count = 0;

  // Runs beside the page's scripts, so that a busy page (a game) does not tear its sound
  var worklet = 'registerProcessor("ct-tap", class extends AudioWorkletProcessor {' +
    'constructor() { super(); this.l = new Float32Array(' + CHUNK + '); this.r = new Float32Array(' + CHUNK + '); this.n = 0; this.quiet = ' + QUIET + '; }' +
    'process(inputs) {' +
    '  const input = inputs[0]; const a = input && input[0]; const b = a && (input[1] || a); const len = a ? a.length : 128;' +
    '  if (a) { this.l.set(a, this.n); this.r.set(b, this.n); } else { this.l.fill(0, this.n, this.n + len); this.r.fill(0, this.n, this.n + len); }' +
    '  this.n += len;' +
    '  if (this.n >= ' + CHUNK + ') {' +
    '    let heard = false; for (let i = 0; i < ' + CHUNK + ' && !heard; i++) heard = Math.abs(this.l[i]) > 1e-5 || Math.abs(this.r[i]) > 1e-5;' +
    '    this.quiet = heard ? 0 : this.quiet + 1;' +
    '    if (this.quiet <= ' + QUIET + ') this.port.postMessage([this.l, this.r]);' +
    '    this.n = 0;' +
    '  }' +
    '  return true;' +
    '} });';

  function byScript(ctx, tap, id) {
    // Where there is no worklet: the page forbids it (its security policy), or comes over http:// from another machine.
    // On the page's own thread, which loses sound while the page is busy for longer than one piece: longer ones on a phone
    var node = ctx.createScriptProcessor(phone ? CHUNK * 4 : CHUNK, 2, 2);
    var quiet = QUIET;
    node.onaudioprocess = function (event) {
      var l = event.inputBuffer.getChannelData(0), r = event.inputBuffer.getChannelData(1);
      var heard = false;
      for (var i = 0; i < l.length && !heard; i++)
        heard = Math.abs(l[i]) > 1e-5 || Math.abs(r[i]) > 1e-5;
      quiet = heard ? 0 : quiet + 1;
      if (quiet <= QUIET)
        piece(id, ctx.sampleRate, l, r);
    };
    connect.call(tap, node);
    connect.call(node, ctx.destination);      // it hands on silence: only this keeps it running
  }

  function tapOf(ctx) {
    var tap = taps.get(ctx);
    if (tap)
      return tap;
    tap = ctx.createGain();
    tap.channelCount = 2;
    tap.channelCountMode = 'explicit';
    taps.set(ctx, tap);
    var id = family + (++count);
    if (ctx.audioWorklet && window.AudioWorkletNode) {
      var url = URL.createObjectURL(new Blob([worklet], { type: 'text/javascript' }));
      ctx.audioWorklet.addModule(url).then(function () {
        var node = new AudioWorkletNode(ctx, 'ct-tap', { numberOfInputs: 1, numberOfOutputs: 1, outputChannelCount: [2] });
        node.port.onmessage = function (event) { piece(id, ctx.sampleRate, event.data[0], event.data[1]); };
        connect.call(tap, node);
        connect.call(node, ctx.destination);
      }).catch(function () { byScript(ctx, tap, id); }).then(function () { URL.revokeObjectURL(url); });
    } else
      byScript(ctx, tap, id);
    return tap;
  }

  function speakers(node) {
    return node instanceof AudioDestinationNode && !(Offline && node.context instanceof Offline);
  }
  AudioNode.prototype.connect = function (to) {
    if (!speakers(to))
      return connect.apply(this, arguments);
    var args = Array.prototype.slice.call(arguments);
    args[0] = tapOf(to.context);
    connect.apply(this, args);
    return to;
  };
  AudioNode.prototype.disconnect = function (from) {
    if (!arguments.length || !speakers(from))
      return disconnect.apply(this, arguments);
    var args = Array.prototype.slice.call(arguments);
    args[0] = tapOf(from.context);
    return disconnect.apply(this, args);
  };

  // ---- <audio> and <video>
  var play = HTMLMediaElement.prototype.play;
  var Context = window.AudioContext || window.webkitAudioContext;
  var mine = null;
  var adopted = new WeakSet();

  function foreign(el) {
    if (el.srcObject)
      return false;
    try {
      var url = new URL(el.currentSrc || el.src || '', location.href);
      return !/^(blob|data):$/.test(url.protocol) && url.origin !== location.origin;
    } catch (e) { return false; }
  }

  /** Its sound comes through our own context from now on. */
  function adopt(el) {
    if (adopted.has(el))
      return;
    adopted.add(el);
    try {
      mine = mine || new Context();
      if (mine.state === 'suspended')
        mine.resume();
      connect.call(mine.createMediaElementSource(el), tapOf(mine));
    } catch (e) { /* the page has it in a context of its own already: that one is tapped */ }
  }

  /** On a phone: silent for good. */
  function hush(el) {
    if (!phone)
      return;
    el.muted = true;
    el.addEventListener('volumechange', function () {
      if (!el.muted)
        el.muted = true;
    });
  }

  HTMLMediaElement.prototype.play = function () {
    var el = this;
    if (adopted.has(el) || !foreign(el) || el.crossOrigin !== null) {
      adopt(el);
      return play.call(el);
    }
    // From another site: only readable when that site allows it, so it is asked that way first
    var at = el.currentTime;
    var muted = el.muted;
    if (phone)
      el.muted = true;
    el.crossOrigin = 'anonymous';
    el.load();
    if (at)
      el.currentTime = at;
    return play.call(el).then(function (value) {
      adopt(el);
      el.muted = muted;
      return value;
    }, function (error) {
      if (error && error.name === 'AbortError')
        throw error;
      // It does not: the page goes on as it would have, only its sound cannot be had
      deaf('site');
      hush(el);
      el.removeAttribute('crossorigin');
      el.load();
      if (at)
        el.currentTime = at;
      return play.call(el);
    });
  };
  // Those that start by themselves (autoplay) or by their own buttons never call play()
  document.addEventListener('play', function (event) {
    var el = event.target;
    if (!(el instanceof HTMLMediaElement) || adopted.has(el))
      return;
    if (el.crossOrigin === null && foreign(el))
      el.play().catch(function () {});
    else
      adopt(el);
  }, true);

  // A voice of the system that reads aloud has no way into the page: on a phone it would speak beside the stream
  if (phone && window.speechSynthesis && window.SpeechSynthesis) {
    SpeechSynthesis.prototype.speak = function (words) {
      deaf('speech');
      setTimeout(function () {
        if (words && words.dispatchEvent)
          words.dispatchEvent(new Event('end'));
      }, 0);
    };
  }
})();
