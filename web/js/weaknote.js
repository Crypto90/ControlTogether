// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// "Weak connection" over the game picture: coplay/include/coplay/weaknote.h in JavaScript, the rule
// of the app (desktop, Android, iOS). test/web/weaknote.test.mjs checks that both answer the same to
// test/web/weaknote-vectors.json.
//
// Shown while, over the last ten seconds, more of the packets got lost on the way (before repairs)
// than the player's "Warn about weak Wi-Fi" share AND the picture lost frames for it. Loss that the
// repairs made up for is no news to the player. Once shown it stays until that has not been so for
// three seconds, so that it does not blink.

export const WEAK_WINDOW_MS = 10000;
export const WEAK_HOLD_MS = 3000;
/** The app's default for "Warn about weak Wi-Fi" (per cent). */
export const WEAK_DEFAULT_PERCENT = 3;

export class WeakNote {
  constructor() {
    this.reset();
  }

  /**
   * One look at the connection, about once a second.
   * @param {number} nowMs
   * @param {number} lossPercent lost on the way before repairs since the last look (< 0: not known now)
   * @param {number} framesLostTotal frames lost after repairs since the start (a smaller one: counted anew)
   * @param {number} limitPercent the player's "Warn about weak Wi-Fi"
   * @returns {boolean} whether the note shows now
   */
  sample(nowMs, lossPercent, framesLostTotal, limitPercent) {
    let frames = 0;
    if (this.haveTotal && framesLostTotal >= this.lastTotal) frames = framesLostTotal - this.lastTotal;
    this.haveTotal = true;
    this.lastTotal = framesLostTotal;
    this.looks.push({ at: nowMs, loss: lossPercent, frames });
    while (this.looks.length && this.looks[0].at + WEAK_WINDOW_MS <= nowMs) this.looks.shift();

    let lossSum = 0;
    let lossCount = 0;
    let framesSum = 0;
    for (const l of this.looks) {
      if (l.loss >= 0) {
        lossSum += l.loss;
        lossCount++;
      }
      framesSum += l.frames;
    }
    const weak = lossCount > 0 && lossSum / lossCount > limitPercent && framesSum > 0;
    if (weak) {
      this.shown = true;
      this.fineSince = null;
    } else if (this.shown) {
      if (this.fineSince === null) this.fineSince = nowMs;
      if (nowMs - this.fineSince >= WEAK_HOLD_MS) {
        this.shown = false;
        this.fineSince = null;
      }
    }
    return this.shown;
  }

  /** A new connection: nothing of the old one counts. */
  reset() {
    this.looks = [];
    this.haveTotal = false;
    this.lastTotal = 0;
    this.shown = false;
    this.fineSince = null;
  }
}
