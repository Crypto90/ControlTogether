// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// Mouse and keyboard for a game on the host's computer, when the host lets this player
// (docs/pc-source.md, section 7). A click on the picture captures the mouse (pointer lock);
// Esc lets it go, as browsers do. Keys travel as USB HID usages: the key's place on the
// keyboard, not its letter, so WASD stay WASD on any layout.

const HID = {
  KeyA: 0x04, KeyB: 0x05, KeyC: 0x06, KeyD: 0x07, KeyE: 0x08, KeyF: 0x09, KeyG: 0x0a, KeyH: 0x0b,
  KeyI: 0x0c, KeyJ: 0x0d, KeyK: 0x0e, KeyL: 0x0f, KeyM: 0x10, KeyN: 0x11, KeyO: 0x12, KeyP: 0x13,
  KeyQ: 0x14, KeyR: 0x15, KeyS: 0x16, KeyT: 0x17, KeyU: 0x18, KeyV: 0x19, KeyW: 0x1a, KeyX: 0x1b,
  KeyY: 0x1c, KeyZ: 0x1d,
  Digit1: 0x1e, Digit2: 0x1f, Digit3: 0x20, Digit4: 0x21, Digit5: 0x22, Digit6: 0x23, Digit7: 0x24,
  Digit8: 0x25, Digit9: 0x26, Digit0: 0x27,
  Enter: 0x28, Escape: 0x29, Backspace: 0x2a, Tab: 0x2b, Space: 0x2c, Minus: 0x2d, Equal: 0x2e,
  BracketLeft: 0x2f, BracketRight: 0x30, Backslash: 0x31, Semicolon: 0x33, Quote: 0x34, Backquote: 0x35,
  Comma: 0x36, Period: 0x37, Slash: 0x38, CapsLock: 0x39,
  F1: 0x3a, F2: 0x3b, F3: 0x3c, F4: 0x3d, F5: 0x3e, F6: 0x3f, F7: 0x40, F8: 0x41, F9: 0x42, F10: 0x43,
  F11: 0x44, F12: 0x45, PrintScreen: 0x46, ScrollLock: 0x47,
  Insert: 0x49, Home: 0x4a, PageUp: 0x4b, Delete: 0x4c, End: 0x4d, PageDown: 0x4e,
  ArrowRight: 0x4f, ArrowLeft: 0x50, ArrowDown: 0x51, ArrowUp: 0x52,
  NumLock: 0x53, NumpadDivide: 0x54, NumpadMultiply: 0x55, NumpadSubtract: 0x56, NumpadAdd: 0x57,
  NumpadEnter: 0x58, Numpad1: 0x59, Numpad2: 0x5a, Numpad3: 0x5b, Numpad4: 0x5c, Numpad5: 0x5d,
  Numpad6: 0x5e, Numpad7: 0x5f, Numpad8: 0x60, Numpad9: 0x61, Numpad0: 0x62, NumpadDecimal: 0x63,
  IntlBackslash: 0x64, ContextMenu: 0x65,
  ControlLeft: 0xe0, ShiftLeft: 0xe1, AltLeft: 0xe2, MetaLeft: 0xe3,
  ControlRight: 0xe4, ShiftRight: 0xe5, AltRight: 0xe6, MetaRight: 0xe7,
};

const MAX_KEYS = 16;

export class KeyMouse {
  /**
   * @param {HTMLElement} target what a click captures the mouse on (the picture)
   * @param {(state: object) => void} onChange gets {buttons, moveX, moveY, wheelY, wheelX, keys}
   * @param {(e: KeyboardEvent) => boolean} isShortcut keys the page keeps (the stream menu's)
   */
  constructor(target, onChange, isShortcut) {
    this.target = target;
    this.onChange = onChange;
    this.isShortcut = isShortcut;
    this.on = false;
    this.state = { buttons: 0, moveX: 0, moveY: 0, wheelY: 0, wheelX: 0, keys: [] };
    this.handlers = {
      click: () => {
        if (this.on && !this.locked && this.target.requestPointerLock) {
          try {
            const p = this.target.requestPointerLock({ unadjustedMovement: true });
            if (p && p.catch) p.catch(() => this.target.requestPointerLock());
          } catch (e) {
            this.target.requestPointerLock();
          }
        }
      },
      lockChange: () => {
        if (!this.locked) this.letGo();
      },
      keydown: (e) => this.key(e, true),
      keyup: (e) => this.key(e, false),
      mousemove: (e) => {
        if (!this.locked) return;
        const scale = window.devicePixelRatio || 1;
        this.state.moveX = (this.state.moveX + Math.round(e.movementX * scale)) | 0;
        this.state.moveY = (this.state.moveY + Math.round(e.movementY * scale)) | 0;
        this.emit();
      },
      button: (e) => {
        if (!this.locked) return;
        e.preventDefault();
        // The same bits as on the wire: left, right, middle, back, forward
        this.state.buttons = e.buttons & 0x1f;
        this.emit();
      },
      wheel: (e) => {
        if (!this.locked) return;
        e.preventDefault();
        // In 1/120 of a notch, up and right positive; browsers count pixels, lines or pages down
        const unit = e.deltaMode === 1 ? 40 : e.deltaMode === 2 ? 120 : 1.2;
        this.state.wheelY = (this.state.wheelY - Math.round(e.deltaY * unit)) | 0;
        this.state.wheelX = (this.state.wheelX + Math.round(e.deltaX * unit)) | 0;
        this.emit();
      },
      menu: (e) => {
        if (this.locked) e.preventDefault();
      },
      blur: () => {
        this.letGo();
        this.stage.style.cursor = '';
      },
    };
  }

  get locked() {
    return document.pointerLockElement === this.target;
  }

  static supported() {
    return !!(document.body && document.body.requestPointerLock);
  }

  setOn(on) {
    if (on === this.on) return;
    this.on = on;
    const h = this.handlers;
    if (on) {
      this.target.addEventListener('click', h.click);
      document.addEventListener('pointerlockchange', h.lockChange);
      // Before the page's own key handling (the keyboard as a controller)
      window.addEventListener('keydown', h.keydown, true);
      window.addEventListener('keyup', h.keyup, true);
      document.addEventListener('mousemove', h.mousemove);
      document.addEventListener('mousedown', h.button);
      document.addEventListener('mouseup', h.button);
      document.addEventListener('wheel', h.wheel, { passive: false });
      document.addEventListener('contextmenu', h.menu);
      window.addEventListener('blur', h.blur);
    } else {
      this.target.removeEventListener('click', h.click);
      document.removeEventListener('pointerlockchange', h.lockChange);
      window.removeEventListener('keydown', h.keydown, true);
      window.removeEventListener('keyup', h.keyup, true);
      document.removeEventListener('mousemove', h.mousemove);
      document.removeEventListener('mousedown', h.button);
      document.removeEventListener('mouseup', h.button);
      document.removeEventListener('wheel', h.wheel);
      document.removeEventListener('contextmenu', h.menu);
      window.removeEventListener('blur', h.blur);
      if (this.locked) document.exitPointerLock();
      this.letGo();
    }
  }

  key(e, down) {
    if (!this.locked) return;
    if (down && this.isShortcut && this.isShortcut(e)) {
      // The stream menu opens and the mouse comes back
      document.exitPointerLock();
      return;
    }
    const hid = HID[e.code];
    if (!hid) return;
    e.preventDefault();
    e.stopImmediatePropagation();
    if (e.repeat) return;
    const keys = this.state.keys;
    const at = keys.indexOf(hid);
    if (down && at < 0 && keys.length < MAX_KEYS) keys.push(hid);
    else if (!down && at >= 0) keys.splice(at, 1);
    else return;
    this.emit();
  }

  /** Nothing held any more: the mouse came back, the window went to the background. */
  letGo() {
    if (!this.state.buttons && !this.state.keys.length) return;
    this.state.buttons = 0;
    this.state.keys = [];
    this.emit();
  }

  emit() {
    this.onChange({ ...this.state, keys: this.state.keys.slice() });
  }
}

/** How long a tap's click is held: a few of the page's input frames (session.js, INPUT_BURST). */
export const CLICK_HOLD_MS = 80;

/** A mouse event's button as the bit of its buttons (left 1, right 2, middle 4, back 8, forward 16). */
export function buttonBit(button) {
  return [1, 4, 2, 8, 16][button] || 0;
}

/**
 * Remote desktop (docs/remote-desktop.md), where the host lets this player control its computer:
 * the pointer is free and seen, and where it is over the picture is where the host's pointer goes;
 * clicks, the wheel and the keys go there too. The page keeps only its stream menu's key. In full
 * screen the browser may let the page have the keys it keeps otherwise (Keyboard Lock: Alt+Tab,
 * the Windows key, Ctrl+W); elsewhere they stay the browser's.
 */
export class DesktopControl {
  /**
   * @param {HTMLElement} stage where the picture is (its canvases take the clicks)
   * @param {() => ({left: number, top: number, width: number, height: number}|null)} pictureRect
   *   where the picture is drawn on the page, in its pixels; null without one
   * @param {(state: object) => void} onChange gets {buttons, moveX, moveY, wheelY, wheelX, keys, absolute, x, y}
   * @param {(e: KeyboardEvent) => boolean} isShortcut keys the page keeps (the stream menu's)
   * @param {() => boolean} paused the page has the keys now (a menu or a window of its own is open)
   * @param {() => boolean} [pointerShown] the host's pointer is drawn into the picture (not in Steam's
   *   Game Mode, where gamescope draws none): this page's own is then hidden over the picture
   */
  constructor(stage, pictureRect, onChange, isShortcut, paused, pointerShown) {
    this.stage = stage;
    this.pictureRect = pictureRect;
    this.onChange = onChange;
    this.isShortcut = isShortcut;
    this.paused = paused || (() => false);
    this.pointerShown = pointerShown || (() => true);
    this.on = false;
    this.state = { buttons: 0, moveX: 0, moveY: 0, wheelY: 0, wheelX: 0, keys: [], absolute: true, x: 32768, y: 32768 };
    /** Fingers on the picture (a phone, a tablet): by pointer id, where each is. */
    this.fingers = new Map();
    /** The finger's gesture: when and where it began, how far it went, whether two fingers turn the wheel. */
    this.gesture = null;
    /** When a finger last let go: the mouse events a browser makes up after a touch are not clicks of their own. */
    this.lastTouchMs = -1e9;
    this.releaseTimer = 0;
    const onPicture = (e) => !!e.target && (e.target.tagName === 'CANVAS' || e.target === this.stage) && this.stage.contains(e.target);
    const fromTouch = () => performance.now() - this.lastTouchMs < 1000 || this.fingers.size > 0;
    this.handlers = {
      move: (e) => {
        if (fromTouch()) return;
        this.cursor(e.clientX, e.clientY);
        if (this.paused()) return;
        if (this.point(e.clientX, e.clientY)) this.emit();
      },
      down: (e) => {
        if (this.paused() || !onPicture(e) || fromTouch()) return;
        e.preventDefault();
        this.point(e.clientX, e.clientY);
        // The buttons held (Safari may say none for a click it makes up): at least the one pressed
        this.state.buttons = (e.buttons & 0x1f) || (this.state.buttons | buttonBit(e.button));
        this.emit();
      },
      up: (e) => {
        // Seen wherever it is let go, so that nothing stays held
        if (!this.state.buttons || fromTouch()) return;
        this.state.buttons = e.buttons & 0x1f & ~buttonBit(e.button);
        this.emit();
      },
      // A finger on the picture, as the app's remote desktop on a phone (ui/Desktop.kt): where it
      // touches the pointer is, a tap clicks, a touch held half a second clicks with the right
      // button, two fingers up and down turn the wheel
      touchDown: (e) => {
        if (e.pointerType !== 'touch' || this.paused() || !onPicture(e)) return;
        e.preventDefault();
        this.fingers.set(e.pointerId, { x: e.clientX, y: e.clientY });
        if (this.fingers.size === 1) {
          this.gesture = { startMs: performance.now(), moved: 0, two: false, wheel: 0 };
          if (this.point(e.clientX, e.clientY)) this.emit();
        } else if (this.gesture) this.gesture.two = true;
      },
      touchMove: (e) => {
        const f = this.fingers.get(e.pointerId);
        if (!f || !this.gesture) return;
        e.preventDefault();
        const dx = e.clientX - f.x;
        const dy = e.clientY - f.y;
        f.x = e.clientX;
        f.y = e.clientY;
        if (this.fingers.size >= 2) {
          // The wheel: a notch (120) each 40 pixels the fingers go, as the app's
          this.gesture.wheel += dy / this.fingers.size;
          const notches = Math.trunc(this.gesture.wheel / 40);
          if (notches) {
            this.gesture.wheel -= notches * 40;
            this.state.wheelY = (this.state.wheelY - notches * 120) | 0;
            this.emit();
          }
          return;
        }
        this.gesture.moved += Math.abs(dx) + Math.abs(dy);
        if (this.point(e.clientX, e.clientY)) this.emit();
      },
      touchUp: (e) => {
        if (!this.fingers.delete(e.pointerId)) return;
        this.lastTouchMs = performance.now();
        if (this.fingers.size || !this.gesture) return;
        const g = this.gesture;
        this.gesture = null;
        if (e.type === 'pointercancel' || g.two || g.moved >= 24) return;
        this.click(performance.now() - g.startMs > 500 ? 2 : 1);
      },
      wheel: (e) => {
        if (this.paused() || !onPicture(e)) return;
        e.preventDefault();
        const unit = e.deltaMode === 1 ? 40 : e.deltaMode === 2 ? 120 : 1.2;
        this.state.wheelY = (this.state.wheelY - Math.round(e.deltaY * unit)) | 0;
        this.state.wheelX = (this.state.wheelX + Math.round(e.deltaX * unit)) | 0;
        this.emit();
      },
      menu: (e) => {
        if (onPicture(e)) e.preventDefault();
      },
      keydown: (e) => this.key(e, true),
      keyup: (e) => this.key(e, false),
      blur: () => this.letGo(),
      fullscreen: () => this.lockKeys(),
    };
  }

  static supported() {
    return true;
  }

  /**
   * A tap's click: pressed long enough that the press itself arrives (the page's input goes
   * unordered, and each change is sent again a few times), then let go.
   */
  click(bit) {
    clearTimeout(this.releaseTimer);
    this.state.buttons = bit;
    this.emit();
    this.releaseTimer = setTimeout(() => {
      this.state.buttons = 0;
      this.emit();
    }, CLICK_HOLD_MS);
  }

  setOn(on) {
    if (on === this.on) return;
    this.on = on;
    const h = this.handlers;
    if (on) {
      document.addEventListener('mousemove', h.move);
      this.stage.addEventListener('mousedown', h.down);
      document.addEventListener('mouseup', h.up);
      this.stage.addEventListener('pointerdown', h.touchDown);
      this.stage.addEventListener('pointermove', h.touchMove, { passive: false });
      document.addEventListener('pointerup', h.touchUp);
      document.addEventListener('pointercancel', h.touchUp);
      // The fingers are the pointer's, not the page's scrolling and zooming
      this.stage.style.touchAction = 'none';
      this.stage.addEventListener('wheel', h.wheel, { passive: false });
      this.stage.addEventListener('contextmenu', h.menu);
      // Before the page's own key handling (the keyboard as a controller)
      window.addEventListener('keydown', h.keydown, true);
      window.addEventListener('keyup', h.keyup, true);
      window.addEventListener('blur', h.blur);
      document.addEventListener('fullscreenchange', h.fullscreen);
      this.stage.classList.add('desktop');
    } else {
      document.removeEventListener('mousemove', h.move);
      this.stage.removeEventListener('mousedown', h.down);
      document.removeEventListener('mouseup', h.up);
      this.stage.removeEventListener('pointerdown', h.touchDown);
      this.stage.removeEventListener('pointermove', h.touchMove);
      document.removeEventListener('pointerup', h.touchUp);
      document.removeEventListener('pointercancel', h.touchUp);
      this.stage.style.touchAction = '';
      this.fingers.clear();
      this.gesture = null;
      clearTimeout(this.releaseTimer);
      this.stage.removeEventListener('wheel', h.wheel);
      this.stage.removeEventListener('contextmenu', h.menu);
      window.removeEventListener('keydown', h.keydown, true);
      window.removeEventListener('keyup', h.keyup, true);
      window.removeEventListener('blur', h.blur);
      document.removeEventListener('fullscreenchange', h.fullscreen);
      this.stage.classList.remove('desktop');
      this.stage.style.cursor = '';
      this.letGo();
    }
    this.lockKeys();
  }

  /**
   * This page's pointer hidden where it is over the picture (the host's own is drawn in it), shown
   * over the bars around it, over the menu, and where the host's is not drawn (Game Mode). As in the app.
   */
  cursor(clientX, clientY) {
    const r = this.pictureRect();
    const over = !!r && r.width > 0 && r.height > 0 && clientX >= r.left && clientX < r.left + r.width
      && clientY >= r.top && clientY < r.top + r.height;
    const hide = this.on && over && !this.paused() && this.pointerShown();
    const want = hide ? 'none' : '';
    if (this.stage.style.cursor !== want) this.stage.style.cursor = want;
  }

  /** In full screen, the keys the browser keeps otherwise, where it lets the page have them. */
  lockKeys() {
    const kb = navigator.keyboard;
    if (!kb || !kb.lock) return;
    if (this.on && document.fullscreenElement) kb.lock().catch(() => {});
    else if (kb.unlock) kb.unlock();
  }

  /** The pointer at this place on the page: true if it moved over the picture. */
  point(clientX, clientY) {
    const r = this.pictureRect();
    if (!r || r.width <= 0 || r.height <= 0) return false;
    const fx = (clientX - r.left) / r.width;
    const fy = (clientY - r.top) / r.height;
    const x = Math.round(Math.max(0, Math.min(1, fx)) * 65535);
    const y = Math.round(Math.max(0, Math.min(1, fy)) * 65535);
    if (x === this.state.x && y === this.state.y) return false;
    this.state.x = x;
    this.state.y = y;
    return true;
  }

  key(e, down) {
    if (this.paused()) return;
    if (down && this.isShortcut && this.isShortcut(e)) {
      // The stream menu opens: what is held is let go of there
      this.letGo();
      return;
    }
    const hid = HID[e.code];
    if (!hid) return;
    e.preventDefault();
    e.stopImmediatePropagation();
    if (e.repeat) return;
    const keys = this.state.keys;
    const at = keys.indexOf(hid);
    if (down && at < 0 && keys.length < MAX_KEYS) keys.push(hid);
    else if (!down && at >= 0) keys.splice(at, 1);
    else return;
    this.emit();
  }

  /** Nothing held any more: the menu opened, the window went to the background. */
  letGo() {
    if (!this.state.buttons && !this.state.keys.length) return;
    this.state.buttons = 0;
    this.state.keys = [];
    this.emit();
  }

  emit() {
    this.onChange({ ...this.state, keys: this.state.keys.slice() });
  }
}

/**
 * Where a canvas shows its picture on the page: its box (scaled by a CSS transform as it is),
 * and inside it the picture's own proportions unless it is stretched to fill it.
 */
export function canvasPictureRect(canvas) {
  if (!canvas || !canvas.width || !canvas.height) return null;
  const r = canvas.getBoundingClientRect();
  if (!r.width || !r.height) return null;
  const fit = canvas.style.objectFit || (typeof getComputedStyle === 'function' ? getComputedStyle(canvas).objectFit : 'contain');
  if (fit === 'fill') return { left: r.left, top: r.top, width: r.width, height: r.height };
  const s = Math.min(r.width / canvas.width, r.height / canvas.height);
  const w = canvas.width * s;
  const h = canvas.height * s;
  return { left: r.left + (r.width - w) / 2, top: r.top + (r.height - h) / 2, width: w, height: h };
}
