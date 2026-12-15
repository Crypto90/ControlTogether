// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The highlights of a game night (docs/supporters.md "Your game night"): coplay's rule
// (coplay/include/coplay/highlights.h) in JavaScript, step by step the same, so that the page picks
// the moments the apps pick (test/web/highlights.test.mjs runs both through the same evenings).
//
// Every half second the page tells what it hears and sees of each player: how loud their voice is,
// how many buttons they pressed, which emotes they sent; and who is there. Each moment gets a score
// for what it is (KINDS); a player's loudness and pace count against their own usual. Nothing of it
// leaves the browser: step() says when to keep a picture of the game (from leadMs(kind) before), and
// best() in which order to offer them: the three strongest first, at least three minutes apart, each
// kind once where the evening has others, then the rest. numbers() is the evening in numbers, as the
// C++ rule counts it (GetNumbers()), for the card "The evening in numbers".

export const STEP_MS = 500;
export const APART_MS = 180000;
export const KEPT = 10;

/** The kinds, as the C++ rule names them. */
export const KINDS = ['laugh', 'loud', 'lostIt', 'calm', 'rush', 'allHands', 'bigMoment', 'gg', 'cheer', 'surprise', 'crew', 'joined', 'last'];

/** How long before the moment the picture is taken: a laugh comes after what was funny. */
export function leadMs(kind) {
  return { laugh: 1500, loud: 1000, lostIt: 1000, calm: 500, gg: 2000, cheer: 2000, surprise: 1500 }[kind] || 0;
}

/**
 * Which feeling an emote is, by its id in its pack (emotemotion.js EMOTE_PACKS): GG, a laugh, cheering, surprise;
 * the rest none ("loud" stands for none). coplay/highlights.h Feeling() has the same lists. A look's pack (data)
 * names its emotes' feelings itself: the game night is handed that word ("cheer") instead of the id.
 */
export const FEELINGS = {
  gg: ['gg', 'trophy', 'crown'],
  laugh: ['laugh', 'lol', 'cat'],
  cheer: ['fire', 'heart', 'thumbs', 'clap', 'bolt', 'party', 'star', 'yes', 'nice', 'pow', 'boom', 'penguin', 'bunny',
    'rocket', 'shooting', 'cake', 'pizza', 'nat20', 'levelup', 'highfive', 'squad', 'cheers', 'hug', 'bff', 'match', 'backup',
    'cheer'],
  surprise: ['wow', 'shock', 'omg', 'popcorn', 'frog', 'ufo', 'meteor', 'ghost', 'dragon', 'nooo', 'surprise'],
};

function feeling(name) {
  for (const [kind, names] of Object.entries(FEELINGS)) if (names.includes(name)) return kind;
  return 'loud';
}

const clamp = (v) => (v < 0 ? 0 : v > 1 ? 1 : v);

export class Highlights {
  constructor() {
    this.started = false;
    this.startMs = 0;
    this.mostPresent = 0;
    this.quietMs = 0;
    this.quietWasMs = 0;
    this.quietEndMs = 0;
    this.lastId = 0;
    /** @type {Map<number, {voices: number[], presses: number[], voiceBase: number, pressBase: number}>} */
    this.seen = new Map();
    this.sent = [];
    /** @type {Array<{id: number, kind: string, at: number, score: number, who: number}>} */
    this.kept = [];
    /** @type {Array<{id: number, talkMs: number, presses: number, emotes: number, loudest: number}>} */
    this.tallies = [];
    this.minutes = [];
    this.lastMs = 0;
    this.longestQuietMs = 0;
    this.laughs = 0;
    this.laughing = false;
  }

  #tally(id) {
    let t = this.tallies.find((x) => x.id === id);
    if (!t) this.tallies.push((t = { id, talkMs: 0, presses: 0, emotes: 0, loudest: 0 }));
    return t;
  }

  /**
   * One half second.
   * @param {number} now milliseconds
   * @param {Array<{id: number, voice: number, presses: number, controller: boolean}>} players who is there
   * @param {Array<{id: number, name: string}>} emotes sent in it
   * @returns {number} the id of a moment to keep a picture of, or 0
   */
  step(now, players, emotes = []) {
    if (!this.started) {
      this.started = true;
      this.startMs = now;
    }
    const best = { kind: 'loud', score: 0, who: 0 };
    const offer = (kind, score, who) => {
      if (score > best.score) Object.assign(best, { kind, score, who });
    };

    // Who is new, who is the most there have been
    const present = players.length;
    for (const p of players) {
      if (this.seen.has(p.id)) continue;
      this.seen.set(p.id, { voices: [], presses: [], voiceBase: 0.06, pressBase: 0.5 });
      this.#tally(p.id);
      if (now >= this.startMs + 300000) offer('joined', 36, p.id);
    }
    if (present > this.mostPresent) {
      this.mostPresent = present;
      if (present >= 3 && now >= this.startMs + 120000) offer('crew', 35, 0);
    }

    // Voices: each against their own usual, over the last two seconds
    let total = 0;
    let excited = 0;
    let ratioSum = 0;
    let loudest = 0;
    let loudestRatio = 0;
    for (const p of players) {
      const s = this.seen.get(p.id);
      s.voices.push(clamp(p.voice));
      while (s.voices.length > 4) s.voices.shift();
      let avg = 0;
      for (const v of s.voices) avg += v;
      avg /= s.voices.length;
      total += avg;
      const ratio = avg / Math.max(s.voiceBase, 0.05);
      if (avg >= 0.15 && ratio >= 2.2) {
        excited++;
        ratioSum += ratio;
      }
      if (avg >= 0.35 && ratio >= 4.0 && ratio > loudestRatio) {
        loudest = p.id;
        loudestRatio = ratio;
      }
      const t = this.#tally(p.id);
      if (clamp(p.voice) >= 0.1) t.talkMs += STEP_MS;
      t.presses += p.presses;
      if (avg > t.loudest) t.loudest = avg;
    }
    const laugh = excited >= 3 || (excited >= 2 && present <= 3);
    if (laugh && !this.laughing) this.laughs++;
    this.laughing = laugh;
    if (laugh) offer('laugh', Math.min(100, 60 + 8 * (excited - 2) + 20 * Math.min(1, (ratioSum / excited - 2.2) / 4)), 0);
    else if (loudest !== 0 && excited === 1) offer('lostIt', 50 + 10 * Math.min(2, (loudestRatio - 4) / 2), loudest);
    if (!laugh && total >= 0.6) offer('loud', Math.min(90, 40 + 40 * (total - 0.6)), 0);
    // After a long quiet (just now, or ended in the last three seconds), the burst is the calm before the storm
    const afterQuiet = this.quietMs >= 20000 || (this.quietWasMs >= 20000 && now <= this.quietEndMs + 3000);
    if (afterQuiet && total >= 0.45) offer('calm', 82 + 10 * Math.min(1, total - 0.45), 0);

    // Buttons: the pace of the last ten seconds against everybody's usual
    let roomRate = 0;
    let roomBase = 0;
    let withController = 0;
    let busy = 0;
    let fastest = 0;
    let fastestRatio = 0;
    for (const p of players) {
      const s = this.seen.get(p.id);
      s.presses.push(p.presses);
      while (s.presses.length > 20) s.presses.shift();
      let sum = 0;
      for (const n of s.presses) sum += n;
      const rate = sum / 10;
      roomRate += rate;
      roomBase += s.pressBase;
      if (p.controller) {
        // Busy: at least two presses a second over the last two seconds, three times their usual
        withController++;
        let recent = 0;
        for (let i = Math.max(0, s.presses.length - 4); i < s.presses.length; i++) recent += s.presses[i];
        if (recent >= 4 && recent >= 6 * s.pressBase) busy++;
      }
      const ratio = rate / Math.max(s.pressBase, 0.5);
      if (rate >= 4 && ratio >= 3 && ratio > fastestRatio) {
        fastest = p.id;
        fastestRatio = ratio;
      }
    }
    const roomRatio = roomRate / Math.max(roomBase, 0.5);
    const rush = roomRate >= 3 && roomRatio >= 2.5;
    if (rush) offer('rush', 50 + Math.min(35, 10 * (roomRatio - 2.5)), 0);
    else if (fastest !== 0) offer('bigMoment', 52 + Math.min(20, 5 * (fastestRatio - 3)), fastest);
    if (withController >= 2 && busy === withController && (busy >= 3 || players.length === busy)) {
      offer('allHands', Math.min(85, 58 + 6 * (busy - 2)), 0);
    }

    // Emotes: two or more players sending the same feeling within ten seconds
    for (const e of emotes) {
      this.sent.push({ at: now, id: e.id, feeling: feeling(e.name) });
      if (this.seen.has(e.id)) this.#tally(e.id).emotes++;
    }
    while (this.sent.length && this.sent[0].at + 10000 <= now) this.sent.shift();
    const feelings = ['gg', 'laugh', 'cheer', 'surprise'];
    const bases = [75, 72, 70, 72];
    feelings.forEach((f, i) => {
      const who = [];
      for (const s of this.sent) if (s.feeling === f && !who.includes(s.id)) who.push(s.id);
      if (who.length < 2) return;
      offer(f, Math.min(95, bases[i] + 5 * (who.length - 2)), 0);
      // Once for the burst
      this.sent = this.sent.filter((s) => s.feeling !== f);
    });

    // What is usual now: each player's voice over about a minute and a half, their pace over about
    // three minutes; the room's quiet
    for (const p of players) {
      const s = this.seen.get(p.id);
      s.voiceBase += (clamp(p.voice) - s.voiceBase) / 180;
      s.pressBase += (p.presses * 2 - s.pressBase) / 360;
    }
    // The minute's liveliness: the voices, the pace, and the moment the step found
    const level = Math.min(100, 70 * total + 6 * roomRate + 0.3 * best.score);
    const minute = Math.floor((now - this.startMs) / 60000);
    while (this.minutes.length <= minute) this.minutes.push({ sum: 0, count: 0, peak: 0 });
    this.minutes[minute].sum += level;
    this.minutes[minute].count++;
    if (level > this.minutes[minute].peak) this.minutes[minute].peak = level;
    this.lastMs = now;

    if (total < 0.08) {
      this.quietMs += STEP_MS;
      if (this.quietMs > this.longestQuietMs) this.longestQuietMs = this.quietMs;
    } else if (this.quietMs > 0) {
      this.quietWasMs = this.quietMs;
      this.quietEndMs = now;
      this.quietMs = 0;
    }
    return best.score > 0 ? this.#keep(now, best) : 0;
  }

  /** The evening is over: the last round, as a moment of its own; its id (a picture of now) or 0. */
  end(now) {
    if (this.started && now > this.lastMs) this.lastMs = now;
    return this.#keep(now, { kind: 'last', score: 25, who: 0 });
  }

  /**
   * The evening in numbers so far: {lengthMs, curve (how lively each minute was, 0 to 100), laughs,
   * longestQuietMs, players [{id, talkMs, presses, emotes, loudest}] in the order they came}.
   */
  numbers() {
    return {
      lengthMs: this.started ? this.lastMs - this.startMs : 0,
      curve: this.minutes.map((m) => Math.floor(((m.count ? m.sum / m.count : 0) + m.peak) / 2 + 0.5)),
      laughs: this.laughs,
      longestQuietMs: this.longestQuietMs,
      players: this.tallies.map((t) => ({ ...t })),
    };
  }

  /**
   * The best `n` of the evening, best first: by score, a kind already chosen counting 40 % less each
   * time, so that a lively evening shows three different moments.
   */
  best(n = 3) {
    const left = this.kept.slice();
    const out = [];
    const chosen = new Map();
    while (out.length < n && left.length) {
      let pick = 0;
      let pickScore = -1;
      for (let i = 0; i < left.length; i++) {
        let s = left[i].score;
        for (let k = 0; k < (chosen.get(left[i].kind) || 0); k++) s *= 0.6;
        if (s > pickScore || (s === pickScore && left[i].at < left[pick].at)) {
          pick = i;
          pickScore = s;
        }
      }
      chosen.set(left[pick].kind, (chosen.get(left[pick].kind) || 0) + 1);
      out.push(left[pick]);
      left.splice(pick, 1);
    }
    return out.map((m) => ({ ...m }));
  }

  #keep(now, c) {
    for (let i = 0; i < this.kept.length; i++) {
      const m = this.kept[i];
      if (Math.abs(m.at - now) >= APART_MS) continue;
      if (c.score <= m.score) return 0;
      this.kept[i] = { id: ++this.lastId, kind: c.kind, at: now, score: c.score, who: c.who };
      // Another kept one may now be close too: the better one of them stays
      this.#tidy();
      return this.lastId;
    }
    if (this.kept.length >= KEPT) {
      let low = 0;
      for (let i = 1; i < this.kept.length; i++) if (this.kept[i].score < this.kept[low].score) low = i;
      if (c.score <= this.kept[low].score) return 0;
      this.kept.splice(low, 1);
    }
    this.kept.push({ id: ++this.lastId, kind: c.kind, at: now, score: c.score, who: c.who });
    return this.lastId;
  }

  #tidy() {
    for (let i = 0; i < this.kept.length; i++) {
      for (let j = i + 1; j < this.kept.length; j++) {
        if (Math.abs(this.kept[i].at - this.kept[j].at) >= APART_MS) continue;
        this.kept.splice(this.kept[i].score >= this.kept[j].score ? j : i, 1);
        this.#tidy();
        return;
      }
    }
  }
}
