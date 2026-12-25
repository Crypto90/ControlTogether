// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Files out of the friends panel in the phone, tablet and TV apps (friendsapp.js): a web view inside an
// app writes no downloads, so the app takes the file, opens the system's window for it and says how it went.
//
//   panel -> app  {type: 'save-file', id, name, text}
//   app -> panel  ctFileSaved(id, state), first 'open' once the window is up (the player may take any time in
//                 it), then 'saved', 'cancelled' or 'failed'; 'none' at once where the device has no app for files

/** How long the app has to open the window: after that it is taken for one that does not answer. */
const OPEN_MS = 15000;

export class AppFiles {
  #post;
  #openMs;
  #id = 0;
  #waiting = new Map();

  /**
   * @param {(message: object) => void} post a message to the app
   * @param {number} [openMs] for the tests
   */
  constructor(post, openMs = OPEN_MS) {
    this.#post = post;
    this.#openMs = openMs;
  }

  /** Hands a text file to the app; resolves to 'saved', 'cancelled', 'failed', 'none' or 'silent' (no answer). */
  save(name, text) {
    return new Promise((resolve) => {
      const id = ++this.#id;
      const timer = setTimeout(() => this.#end(id, 'silent'), this.#openMs);
      this.#waiting.set(id, { resolve, timer });
      this.#post({ type: 'save-file', id, name, text });
    });
  }

  /** The app's answer (window.ctFileSaved). */
  answered(id, state) {
    const w = this.#waiting.get(id);
    if (!w) return;
    clearTimeout(w.timer);
    if (state !== 'open') this.#end(id, ['saved', 'cancelled', 'none'].includes(state) ? state : 'failed');
  }

  #end(id, state) {
    const w = this.#waiting.get(id);
    if (this.#waiting.delete(id)) w.resolve(state);
  }
}
