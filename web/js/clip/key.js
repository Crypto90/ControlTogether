// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The key that saves a clip, as the player chose it (General, "Clip key"): the app's, gui/src/qmlsettings.cpp
// shortcutFor() and the rest. A page hears its keys only while it is in front. Kept as text: "Alt+KeyK", with the
// letter it writes where the keyboard's place has another one ("Ctrl+KeyY/Z" on a German keyboard), '' for none.

/** A browser keeps Ctrl+K for its address bar: the page's usual one is Alt+K (⌥K). */
export const CLIP_KEY_USUAL = 'Alt+KeyK';

const MAC = /Mac|iPhone|iPad/.test((typeof navigator !== 'undefined' && (navigator.platform || navigator.userAgent)) || '');
const PLACE = /^(?:Key[A-Z]|Digit[0-9]|F(?:[1-9]|1[0-9]|2[0-4]))$/;
/** Reload, full screen and the tools: the browser's. */
const KEEP = ['F5', 'F11', 'F12'];
const MODIFIERS = [['ctrlKey', 'Ctrl', '⌃'], ['altKey', 'Alt', '⌥'], ['shiftKey', 'Shift', '⇧'], ['metaKey', 'Meta', '⌘']];

/** What was pressed, as it is kept; '' where it cannot be one: a letter or a digit needs Ctrl, Alt or ⌘. */
export function keyOf(e) {
  if (!PLACE.test(e.code) || KEEP.includes(e.code)) return '';
  if (e.code[0] !== 'F' && !e.ctrlKey && !e.altKey && !e.metaKey) return '';
  const held = MODIFIERS.filter(([is]) => e[is]).map(([, name]) => `${name}+`).join('');
  const letter = /^[a-z]$/i.test(e.key || '') ? e.key.toUpperCase() : '';
  return held + e.code + (letter && e.code.startsWith('Key') && e.code !== `Key${letter}` ? `/${letter}` : '');
}

/** Kept text that is none (an older page's, a changed storage) is the usual one; '' stays none. */
export function readKey(text) {
  if (text === '') return '';
  return /^(?:Ctrl\+)?(?:Alt\+)?(?:Shift\+)?(?:Meta\+)?(?:Key[A-Z](?:\/[A-Z])?|Digit[0-9]|F(?:[1-9]|1[0-9]|2[0-4]))$/.test(text || '') ? text : CLIP_KEY_USUAL;
}

/** Whether this is that key. */
export function isKey(e, key) {
  if (!key) return false;
  const parts = key.split('/')[0].split('+');
  return e.code === parts[parts.length - 1] && MODIFIERS.every(([is, name]) => !!e[is] === parts.includes(name));
}

/** "Alt+K", on a Mac "⌥K"; '' for none. */
export function keyText(key, mac = MAC) {
  if (!key) return '';
  const [place, letter] = key.split('/');
  const parts = place.split('+');
  const last = letter || parts.pop().replace(/^(?:Key|Digit)/, '');
  return MODIFIERS.filter(([, name]) => parts.includes(name)).map(([, name, sign]) => (mac ? sign : `${name === 'Meta' ? 'Win' : name}+`)).join('') + last;
}

/** What else the page has this key for, in words, or ''. */
export function keyUse(key) {
  const place = key.split('/')[0];
  if (place === 'Alt+KeyT') return 'the chat';
  return place === 'Ctrl+KeyO' || place === 'Meta+KeyO' ? 'the stream menu' : '';
}
