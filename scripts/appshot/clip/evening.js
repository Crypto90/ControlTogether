// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The made-up evening of the clips' pictures: the people of the app's other pictures (../people.py) play the
// website's game. Every press brings the tower's beacon nearer, the twelfth lights it: the moment to keep.

export const GAME = 'Hollow Crown';
export const MADE = Date.UTC(2026, 11, 19, 21, 42);
/** How long it is, in milliseconds. */
export const LENGTH = 11000;

/** `pad`: the free colour without pieces of the looks server; `skin`, `plate`: with them (pieces.js). */
export const PEOPLE = [
  { name: 'Alex', face: 'alex', room: 0, tint: '#a77bff', pad: { shape: 'ds', colour: 'PS5 (galactic purple)' }, skin: 'night-drive', plate: 'neon-night' },
  { name: 'Nova', face: 'nova', room: 1, tint: '#4fd0ff', pad: { shape: 'ds', colour: 'PS5 (starlight blue)' }, skin: 'harbour-light', plate: 'lighthouse' },
  { name: 'Leo', face: 'leo', room: 2, tint: '#3ddba4', pad: { shape: 'xb', colour: 'PS5', own: 'Xbox (velocity green)' }, skin: 'cafe-crema', plate: 'coffee-house' },
  { name: 'Mia', face: 'mia', room: 3, tint: '#ff7ac3', pad: { shape: 'ds4', colour: 'PS5 (nova pink)', own: 'PS4 (rose gold)' }, skin: 'petal-drift', plate: 'sakura-dusk' },
];

// Other names for the same four (clip.mjs --names): the website's people have their own
const names = new URLSearchParams(location.search).get('names');
if (names) names.split(',').forEach((name, i) => { if (PEOPLE[i]) PEOPLE[i].name = name; });

/** What is chosen for each video (scene.js usualLook()). */
export const LOOKS = {
  wide: { format: 0, camsAt: 2, padsAt: 4 },
  upright: { format: 1, layout: 0, x: 0.2 },
};

export const presses = () => [[700, 0], [1400, 1], [1950, 2], [2400, 3], [2800, 0], [3150, 1], [3450, 2], [3750, 3], [4000, 0], [4200, 2], [4400, 1], [4600, 3]]
  .map(([ms, who]) => ({ ms, who }));

/** Where the players look, each way from -1 to 1. */
export function look(ms) {
  const t = ms / 1000;
  return [0.75 * Math.sin(t * 0.75 - 0.9), -0.15 + 0.3 * Math.sin(t * 0.5)];
}

const BUTTONS = ['cross', 'square', 'circle', 'triangle'];

/** One player's controller at a moment: {down: [button], l2, r2, lx, ly, rx, ry} (the sticks -32768 to 32767). */
export function pads(who, ms, list) {
  const t = ms / 1000;
  const down = list.filter((p) => p.who === who && ms >= p.ms && ms < p.ms + 190).map((p) => BUTTONS[(who + Math.floor(p.ms / 900)) % 4]);
  const stick = (v) => Math.round(Math.max(-1, Math.min(1, v)) * 32000);
  const calm = ms > 5000 ? 0.25 : 1;
  const pull = ms > 5200 + who * 220 && ms < 7400 + who * 160 ? Math.max(0, Math.sin((ms - 5200) / 180 + who)) : 0;
  if (pull > 0.8) down.push(who % 2 ? 'r1' : 'l1');
  return { down, l2: 0, r2: Math.round(255 * pull), lx: stick(calm * Math.sin(t * 1.3 + who * 1.9)), ly: stick(calm * 0.8 * Math.cos(t * 1.7 + who)),
    rx: stick(calm * 0.7 * Math.sin(t * 0.9 + who * 2.4)), ry: 0 };
}

/** Who talks: Nova calls it, then everybody is loud. */
export function talks(ms) {
  if (ms > 500 && ms < 2600) return [1];
  if (ms > 3000 && ms < 4300) return [2];
  if (ms > 4900 && ms < 8200) return [0, 1, 2, 3];
  return [];
}

export const emotes = () => [{ ms: 5200, who: 2, pack: 'free', index: 2 }, { ms: 5800, who: 3, pack: 'free', index: 3 }, { ms: 6500, who: 1, pack: 'free', index: 4 }, { ms: 7300, who: 0, pack: 'free', index: 6 }];
export const entrances = () => [];
