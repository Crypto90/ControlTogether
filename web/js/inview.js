// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// What is on the screen, for the long lists of premium pieces (the shop, Controller skins, Your style, as the
// desktop app's controls/InView.qml): a card's picture is made once it comes near the screen, top to bottom, and
// it moves only while it is seen. One IntersectionObserver for each distance, shared by every card; a card gone
// from the page is let go.

/** How far outside the screen a card is already made. */
export const NEAR = '400px 0px';

const observers = new Map();

function observer(margin) {
  let o = observers.get(margin);
  if (o) return o;
  const watched = new Map();
  const io = typeof IntersectionObserver === 'function' ? new IntersectionObserver((entries) => {
    for (const e of entries) {
      const fns = watched.get(e.target);
      if (!fns) continue;
      // gone from the page (drawn anew): no more watching
      if (!e.target.isConnected) {
        io.unobserve(e.target);
        watched.delete(e.target);
      }
      for (const fn of [...fns]) fn(e.isIntersecting && e.target.isConnected);
    }
  }, { rootMargin: margin }) : null;
  o = { io, watched };
  observers.set(margin, o);
  return o;
}

/**
 * Calls seen(true) as `el` comes within `margin` of the screen and seen(false) as it leaves it (or leaves the page).
 * Without IntersectionObserver it counts as seen at once. Returns a function that stops it.
 */
export function watch(el, seen, margin = '0px') {
  const o = observer(margin);
  if (!o.io) {
    seen(true);
    return () => {};
  }
  let fns = o.watched.get(el);
  if (!fns) {
    fns = new Set();
    o.watched.set(el, fns);
    o.io.observe(el);
  }
  fns.add(seen);
  return () => {
    const now = o.watched.get(el);
    if (!now) return;
    now.delete(seen);
    if (!now.size) {
      o.io.unobserve(el);
      o.watched.delete(el);
    }
  };
}

/** Calls make() once, as `el` first comes near the screen (NEAR): the long lists' cards fill themselves so. */
export function whenNear(el, make, margin = NEAR) {
  let done = false;
  let stop = null;
  stop = watch(el, (on) => {
    if (!on || done) return;
    done = true;
    // told at once (no IntersectionObserver): there is nothing to stop yet
    if (stop) stop();
    make();
  }, margin);
  if (done) stop();
  return stop;
}

/**
 * Something that moves only while `el` is seen: start() as it comes on the screen, stop() as it leaves it (and once
 * more as it leaves the page). Nothing moves for somebody who asked for less motion. Returns a function that stops
 * watching (and it).
 */
export function whileSeen(el, start, stop) {
  if (typeof matchMedia === 'function' && matchMedia('(prefers-reduced-motion: reduce)').matches) return () => {};
  let on = false;
  let off = null;
  off = watch(el, (seen) => {
    if (seen === on) return;
    on = seen;
    if (seen) start();
    else stop();
    if (off && el.isConnected === false) off();
  });
  return () => {
    off();
    if (on) stop();
    on = false;
  };
}

/**
 * As whileSeen(), and only while the card it is on (its nearest `.shop-card`, else the element itself) is pointed
 * at or has the keyboard's focus: a list's card moves when one looks at it, never a whole row at once (1.3.5; the
 * look cards' scenes took turns all the time, a row of them flickering). Gives a function that stops watching.
 */
export function whileSeenAndHeld(el, start, stop) {
  let seen = false;
  let held = false;
  let running = false;
  let host = null;
  const update = () => {
    const want = seen && held;
    if (want === running) return;
    running = want;
    if (want) start();
    else stop();
  };
  const enter = () => {
    held = true;
    update();
  };
  const leave = (e) => {
    // focus moving within the card keeps it held
    if (e && e.type === 'focusout' && host && e.relatedTarget && host.contains(e.relatedTarget)) return;
    held = !!(host && host.matches && host.matches(':hover'));
    update();
  };
  const hook = () => {
    if (host) return;
    host = (el.closest && el.closest('.shop-card')) || el;
    host.addEventListener('pointerenter', enter);
    host.addEventListener('pointerleave', leave);
    host.addEventListener('focusin', enter);
    host.addEventListener('focusout', leave);
  };
  const off = whileSeen(el, () => {
    seen = true;
    hook();
    update();
  }, () => {
    seen = false;
    update();
  });
  return () => {
    off();
    if (host) {
      host.removeEventListener('pointerenter', enter);
      host.removeEventListener('pointerleave', leave);
      host.removeEventListener('focusin', enter);
      host.removeEventListener('focusout', leave);
    }
    if (running) stop();
    running = false;
  };
}

/**
 * A few at a time, the latest asked first (where one looks now), in the order asked within a moment (a list's
 * cards top to bottom): the pictures of a long list come in the order they are seen, and a quick scroll past
 * does not keep the ones further down waiting for all those above.
 */
export class Lanes {
  constructor(width = 4, now = () => (typeof performance === 'object' ? performance.now() : Date.now())) {
    this.width = width;
    this.now = now;
    this.running = 0;
    this.waiting = [];
    this.seq = 0;
  }

  /** Runs task() (a promise) when a lane is free; its promise. */
  run(task) {
    return new Promise((resolve, reject) => {
      // a moment: what is asked within 80 ms counts as asked together, in its order
      this.waiting.push({ task, resolve, reject, moment: Math.floor(this.now() / 80), seq: this.seq++ });
      this.next();
    });
  }

  next() {
    while (this.running < this.width && this.waiting.length) {
      let at = 0;
      for (let i = 1; i < this.waiting.length; i++) {
        const a = this.waiting[i];
        const b = this.waiting[at];
        if (a.moment > b.moment || (a.moment === b.moment && a.seq < b.seq)) at = i;
      }
      const job = this.waiting.splice(at, 1)[0];
      this.running++;
      Promise.resolve().then(job.task).then(job.resolve, job.reject).finally(() => {
        this.running--;
        this.next();
      });
    }
  }
}
