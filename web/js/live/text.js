// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Small pieces the live pages share, as the desktop app has them: viewers' text made safe
// (LiveAlerts::Clean), numbers and money written out in English (QLocale(English)), Twitch's
// times and tiers. No page, no DOM: tested in test/web/live.test.mjs.

/** "1,234" as the desktop writes whole numbers (QLocale(QLocale::English)). */
export function number(n) {
  return Math.round(Number(n) || 0).toLocaleString('en-US');
}

/** A number with `places` places after the point, with thousands: "1,240.50". */
export function fixed(n, places) {
  return (Number(n) || 0).toLocaleString('en-US', { minimumFractionDigits: places, maximumFractionDigits: places });
}

/** The blocked words of the alerts' settings ("word, another word"), trimmed, without empty ones. */
export function blockedWords(text) {
  return String(text || '').split(',').map((w) => w.trim()).filter((w) => w.length > 0);
}

function escapeRegExp(s) {
  return s.replace(/[.*+?^${}()|[\]\\]/g, '\\$&');
}

/**
 * A viewer's text made safe to show: one line, no control characters, blocked words hidden by
 * stars, at most `max` characters (the last one an ellipsis when cut).
 */
export function clean(text, max, blocked = []) {
  let out = String(text == null ? '' : text).replace(/[\p{Cc}\p{Cf}]/gu, ' ');
  out = out.replace(/\s+/g, ' ').trim();
  for (const word of blocked) {
    if (!word) continue;
    out = out.replace(new RegExp(escapeRegExp(word), 'gi'), '*'.repeat(word.length));
  }
  if (out.length > max) out = out.slice(0, max - 1).trim() + '…';
  return out;
}

/** "Tier 1", "Tier 2", "Tier 3" from Twitch's "1000", "2000", "3000". */
export function tier(t) {
  if (t === '2000') return 'Tier 2';
  if (t === '3000') return 'Tier 3';
  return 'Tier 1';
}

/** A time as Twitch writes it (RFC 3339, or seconds since 1970) in ms since 1970; 0 when there is none. */
export function timeMs(v) {
  if (typeof v === 'number') return Math.trunc(v) * 1000;
  const s = String(v == null ? '' : v);
  if (!s) return 0;
  if (/^-?\d+$/.test(s)) {
    const secs = Number(s);
    return secs > 0 ? secs * 1000 : 0;
  }
  const t = Date.parse(s.replace(/(\.\d{3})\d+/, '$1'));
  return Number.isFinite(t) ? t : 0;
}

const SYMBOLS = { EUR: '€', USD: '$', GBP: '£', JPY: '¥', CAD: 'CA$', AUD: 'A$' };

/** An amount of money as Twitch sends it ({value, decimal_places, currency}), written out: "€1,240". */
export function money(amount) {
  const a = amount || {};
  const places = Math.max(0, Math.min(4, a.decimal_places == null ? 2 : Number(a.decimal_places) | 0));
  let value = Number(a.value) || 0;
  for (let i = 0; i < places; i++) value /= 10;
  const code = String(a.currency || '').slice(0, 3).toUpperCase();
  const whole = value === Math.trunc(value);
  const n = whole ? number(value) : fixed(value, 2);
  if (SYMBOLS[code]) return SYMBOLS[code] + n;
  return code ? `${n} ${code}` : n;
}

/** As Qt's qHash would spread a login over the chat colours: any stable spread does (the desktop's is its own). */
export function hashText(s) {
  let h = 0;
  for (const c of String(s || '')) h = (Math.imul(h, 31) + c.codePointAt(0)) >>> 0;
  return h;
}

/** A login as the public room list takes it: a-z0-9_, 3 to 25; else "". */
export function roomLogin(login) {
  const l = String(login || '').toLowerCase();
  return /^[a-z0-9_]{3,25}$/.test(l) ? l : '';
}
