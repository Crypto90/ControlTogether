// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// A browser source on a phone, tablet or TV (docs/live-streaming.md, "Browser sources"): what makes a web page lay
// itself out as wide as it was made for (1920 pixels, say) in a web view that is as wide in the screen's own pixels,
// however dense that screen is. Put into every frame before the page's own scripts, in front of pagesound.js; the app
// calls __ctPage(width, scale) after it, and again when the page's size changes. A plain script, as pagesound.js.
(function () {
  'use strict';
  if (window.__ctPage)
    return;
  var want = '';

  /** The page's own words about a phone's screen do not count: it is none here. */
  function put() {
    if (!want)
      return;
    var all = document.querySelectorAll('meta[name="viewport" i]');
    for (var i = 0; i < all.length; i++) {
      if (all[i].getAttribute('content') !== want)
        all[i].setAttribute('content', want);
    }
    var at = document.head || document.documentElement;
    if (!all.length && at) {
      var tag = document.createElement('meta');
      tag.setAttribute('name', 'viewport');
      tag.setAttribute('content', want);
      at.appendChild(tag);
    }
  }
  Object.defineProperty(window, '__ctPage', { value: function (width, scale) {
    if (window !== window.top)
      return;
    want = 'width=' + width + ', initial-scale=' + scale + ', minimum-scale=' + scale + ', maximum-scale=' + scale +
      ', user-scalable=no, shrink-to-fit=no';
    put();
  } });

  /** On an iPhone a video would open over the whole screen. */
  function inline(root) {
    if (root instanceof HTMLVideoElement)
      root.setAttribute('playsinline', '');
    if (root.querySelectorAll) {
      root.querySelectorAll('video:not([playsinline])').forEach(function (v) { v.setAttribute('playsinline', ''); });
    }
  }
  new MutationObserver(function (changes) {
    put();
    changes.forEach(function (c) { c.addedNodes.forEach(inline); });
  }).observe(document, { childList: true, subtree: true, attributes: true, attributeFilter: ['content', 'name'] });
  var play = HTMLMediaElement.prototype.play;
  HTMLMediaElement.prototype.play = function () {
    if (this instanceof HTMLVideoElement)
      inline(this);
    return play.apply(this, arguments);
  };

  // Its sound goes to the app (pagesound.js): it does not interrupt the game's on an iPhone
  try {
    if (navigator.audioSession)
      navigator.audioSession.type = 'ambient';
  } catch (e) { /* an older one */ }
})();
