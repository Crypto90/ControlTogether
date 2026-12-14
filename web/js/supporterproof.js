// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The heart next to a supporter's name, proven as the app proves it (docs/supporters.md): never with
// the supporter key in a session (it opens the project's relay, room links and looks, and a host is
// just another player), but with the looks server's proof "supporter:project" (coplay/ownership.h),
// bound to this browser's own key, made here once (Ed25519, never sent anywhere), and signed for
// each Hello. The key goes to the project's own looks server only, to get that proof.

import { base64UrlDecode, base64UrlEncode } from './bytes.js';
import { DEFAULT_LOOKS_URL } from './servers.js';

const KEY_INSTALLATION = 'psrpt.supporter.installation';
const KEY_OWNER = 'psrpt.supporter.owner';
const KEY_PROOF = 'psrpt.supporter.proof';
const KEY_PROOF_AT = 'psrpt.supporter.proofAt';
/** A new proof now and then while the key lasts, as the app asks (every 6 hours). */
const REFRESH_MS = 6 * 3600 * 1000;
const WORDS = 'psrpt-own1 supporter in this hello';

/** What a guest signs for its supporter's proof: the words and its Hello's nonce (ownership.cpp SupporterChallenge). */
export function supporterChallenge(nonce) {
  const words = new TextEncoder().encode(WORDS);
  const m = new Uint8Array(words.length + nonce.length);
  m.set(words, 0);
  m.set(nonce, words.length);
  return m;
}

/**
 * A proof's payload as the server writes it, when it is a supporter's: {inst, iat, exp}; else null.
 * Its signature is the host's to check (with the proof key built into the apps).
 */
export function readSupporterProof(text) {
  const m = /^psrpt-o1\.([A-Za-z0-9_-]+)\.([A-Za-z0-9_-]+)$/.exec(String(text || ''));
  if (!m || text.length > 400) return null;
  let payload;
  try {
    payload = new TextDecoder().decode(base64UrlDecode(m[1]));
  } catch (e) {
    return null;
  }
  const p = /^\{"v":1,"inst":"([A-Za-z0-9_-]{43})","item":"supporter:project","iat":([0-9]+),"exp":([0-9]+)\}$/.exec(payload);
  return p ? { inst: p[1], iat: Number(p[2]), exp: Number(p[3]) } : null;
}

export class SupporterProof {
  constructor({ storage = globalThis.localStorage, fetcher = (...a) => globalThis.fetch(...a), url = DEFAULT_LOOKS_URL,
    subtle = globalThis.crypto && globalThis.crypto.subtle } = {}) {
    this.storage = storage;
    this.fetcher = fetcher;
    this.url = url;
    this.subtle = subtle;
    this.installationKeys = null;
    this.asking = null;
  }

  get(key) {
    try {
      return this.storage.getItem(key);
    } catch (e) {
      return null;
    }
  }

  set(key, value) {
    try {
      if (value === null) this.storage.removeItem(key);
      else this.storage.setItem(key, value);
    } catch (e) {
      // A browser that keeps nothing: no heart, nothing else lost
    }
  }

  /** This browser's own key pair, made once: {privateKey, pub (base64url, 43)}; null where the browser has no Ed25519. */
  async installation() {
    if (this.installationKeys) return this.installationKeys;
    if (!this.subtle) return null;
    try {
      const kept = JSON.parse(this.get(KEY_INSTALLATION) || 'null');
      if (kept && typeof kept.priv === 'string' && typeof kept.pub === 'string' && kept.pub.length === 43) {
        const privateKey = await this.subtle.importKey('pkcs8', base64UrlDecode(kept.priv), { name: 'Ed25519' }, false, ['sign']);
        this.installationKeys = { privateKey, pub: kept.pub };
        return this.installationKeys;
      }
      const pair = await this.subtle.generateKey({ name: 'Ed25519' }, true, ['sign', 'verify']);
      const priv = base64UrlEncode(new Uint8Array(await this.subtle.exportKey('pkcs8', pair.privateKey)));
      const pub = base64UrlEncode(new Uint8Array(await this.subtle.exportKey('raw', pair.publicKey)));
      this.set(KEY_INSTALLATION, JSON.stringify({ priv, pub }));
      this.installationKeys = { privateKey: pair.privateKey, pub };
      return this.installationKeys;
    } catch (e) {
      return null;
    }
  }

  /** The token the looks server binds this browser's key to (32 random bytes, made once). */
  owner() {
    let token = this.get(KEY_OWNER);
    if (!token || token.length !== 43) {
      token = base64UrlEncode(globalThis.crypto.getRandomValues(new Uint8Array(32)));
      this.set(KEY_OWNER, token);
    }
    return token;
  }

  /** The kept proof when it is this browser's and valid at `now` (Unix seconds); '' otherwise. */
  async kept(now = Date.now() / 1000) {
    const proof = this.get(KEY_PROOF) || '';
    const p = readSupporterProof(proof);
    const mine = p ? await this.installation() : null;
    return p && mine && p.inst === mine.pub && p.exp > now ? proof : '';
  }

  /**
   * A fresh proof for a valid supporter key (`key`), when the kept one is missing, older than 6 hours or
   * `force`; with no key, the kept one goes. Answers whether there is one now.
   */
  async refresh(key, { force = false, now = Date.now() } = {}) {
    if (!key) {
      this.set(KEY_PROOF, null);
      this.set(KEY_PROOF_AT, null);
      return false;
    }
    const at = Number(this.get(KEY_PROOF_AT)) || 0;
    if (!force && (await this.kept(now / 1000)) && now - at < REFRESH_MS) return true;
    if (this.asking) return this.asking;
    this.asking = this.ask(key, now).finally(() => {
      this.asking = null;
    });
    return this.asking;
  }

  async ask(key, now) {
    const mine = await this.installation();
    if (!mine) return false;
    const body = new URLSearchParams({ v: '1', action: 'proof', owner: this.owner(), inst: mine.pub, key });
    try {
      const r = await this.fetcher(this.url, { method: 'POST', body, headers: { 'Content-Type': 'application/x-www-form-urlencoded' } });
      const a = await r.json();
      if (!a || a.ok !== true) return !!(await this.kept(now / 1000));
      const proof = (Array.isArray(a.proofs) ? a.proofs : []).find((p) => {
        const read = readSupporterProof(p);
        return read && read.inst === mine.pub && read.exp > now / 1000;
      });
      // A key that is not valid any more brings none: then the kept one goes too
      this.set(KEY_PROOF, proof || null);
      this.set(KEY_PROOF_AT, String(now));
      return !!proof;
    } catch (e) {
      // The server out of reach: the kept one serves until it runs out
      return !!(await this.kept(now / 1000));
    }
  }

  /** One request to the looks server with these fields; its answer's JSON, or null. */
  async post(fields) {
    try {
      const r = await this.fetcher(this.url, { method: 'POST', body: new URLSearchParams({ v: '1', ...fields }),
        headers: { 'Content-Type': 'application/x-www-form-urlencoded' } });
      const a = await r.json();
      return a && typeof a === 'object' ? a : null;
    } catch (e) {
      return null;
    }
  }

  /** Bring your friends (docs/friends.md): this browser's invite code, how many vouched, the set's code once ours; null when out of reach. */
  async invite() {
    const a = await this.post({ action: 'invite', owner: this.owner() });
    return a && a.ok === true && typeof a.r === 'string' ? { r: a.r, friends: Number(a.friends) || 0, rewarded: a.rewarded === true,
      code: typeof a.code === 'string' ? a.code : '' } : null;
  }

  /**
   * Vouches, as a friend new to ControlTogether who played 20 minutes with the one whose invite code
   * `r` is: signed with this browser's key. True when it counts (or never can: vouched already, one's
   * own, no such invite), false to try again later.
   */
  async vouch(r) {
    const mine = await this.installation();
    if (!mine || typeof r !== 'string') return false;
    let sig;
    try {
      sig = new Uint8Array(await this.subtle.sign({ name: 'Ed25519' }, mine.privateKey, new TextEncoder().encode(`psrpt-vouch1 ${r}`)));
    } catch (e) {
      return false;
    }
    const a = await this.post({ action: 'vouch', r, inst: mine.pub, sig: base64UrlEncode(sig) });
    return !!a && (a.ok === true || ['already', 'own', 'unknown'].includes(a.code));
  }

  /** For a Hello: {proof, sig} signed for its `nonce`, or null without a valid proof. */
  async forHello(nonce) {
    const proof = await this.kept();
    const mine = proof ? await this.installation() : null;
    if (!mine) return null;
    try {
      const sig = new Uint8Array(await this.subtle.sign({ name: 'Ed25519' }, mine.privateKey, supporterChallenge(nonce)));
      return sig.length === 64 ? { proof, sig } : null;
    } catch (e) {
      return null;
    }
  }
}
