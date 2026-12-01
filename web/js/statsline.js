// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The stream statistics in levels, as in the app (gui/include/streamstats.h, from 1.0.0): off, a
// compact line of what the player chose ("60 fps · 3.2 ms · 18 Mbps · 0.2 % loss"), or every row.
// A value that does not apply here is left out, never shown as 0.

export const STATS_OFF = 0;
export const STATS_COMPACT = 1;
export const STATS_DETAILED = 2;

/** What the compact line can show: the same bits as the app's Settings. */
export const ITEM = {
  shownFps: 1,
  arrivingFps: 2,
  roundTrip: 4,
  bitrate: 8,
  loss: 16,
  frames: 32,
  decode: 64,
  encoder: 128,
};
export const ALL_ITEMS = 255;
export const DEFAULT_ITEMS = ITEM.shownFps | ITEM.roundTrip | ITEM.bitrate | ITEM.loss;

/** The choices, with the app's words (Settings › Sound & Wi-Fi). */
export const STATS_ITEMS = [
  { bit: ITEM.shownFps, title: 'Shown frame rate', text: 'Pictures your screen shows a second.' },
  { bit: ITEM.arrivingFps, title: 'Arriving frame rate', text: 'Pictures that arrive a second, before they are shown.' },
  { bit: ITEM.roundTrip, title: 'Round trip', text: 'There and back to the console, the host or the game computer.' },
  { bit: ITEM.bitrate, title: 'Bit rate', text: 'How much of the picture and sound arrives a second.' },
  { bit: ITEM.loss, title: 'Loss', text: 'What gets lost on the way, before it is repaired.' },
  { bit: ITEM.frames, title: 'Lost and dropped frames', text: 'Pictures lost on the way, and the ones dropped here.' },
  { bit: ITEM.decode, title: 'Decode time', text: "A picture's time in this computer's decoder." },
  { bit: ITEM.encoder, title: 'Encoder', text: "A game computer's time to encode a picture." },
];

/** The stream menu's button: off, compact, detailed, off. */
export function nextLevel(level) {
  return level === STATS_OFF ? STATS_COMPACT : level === STATS_COMPACT ? STATS_DETAILED : STATS_OFF;
}

const ms = (v) => (v < 9.95 ? v.toFixed(1) : String(Math.round(v)));
const known = (v) => typeof v === 'number' && Number.isFinite(v) && v >= 0;

/**
 * The compact line: the chosen items that apply, in a fixed order, joined by " · ".
 * @param {{shownFps?: number, arrivingFps?: number, rttMs?: number, mbps?: number, lossPercent?: number,
 *   framesLost?: number, framesDropped?: number, decodeMs?: number, encodeMs?: number}} v
 * @param {number} items ITEM bits
 */
export function compactLine(v, items) {
  const parts = [];
  if ((items & ITEM.shownFps) && known(v.shownFps)) parts.push(`${Math.round(v.shownFps)} fps`);
  if ((items & ITEM.arrivingFps) && known(v.arrivingFps)) parts.push(`${Math.round(v.arrivingFps)} fps in`);
  if ((items & ITEM.roundTrip) && known(v.rttMs)) parts.push(`${ms(v.rttMs)} ms`);
  if ((items & ITEM.bitrate) && known(v.mbps)) parts.push(`${v.mbps < 9.95 ? v.mbps.toFixed(1) : Math.round(v.mbps)} Mbps`);
  if ((items & ITEM.loss) && known(v.lossPercent)) parts.push(`${v.lossPercent.toFixed(1)} % loss`);
  if (items & ITEM.frames) {
    if (known(v.framesLost)) parts.push(`${v.framesLost} lost`);
    if (known(v.framesDropped) && v.framesDropped > 0) parts.push(`${v.framesDropped} dropped`);
  }
  if ((items & ITEM.decode) && known(v.decodeMs)) parts.push(`${ms(v.decodeMs)} ms decode`);
  if ((items & ITEM.encoder) && known(v.encodeMs)) parts.push(`${ms(v.encodeMs)} ms encode`);
  return parts.join(' · ');
}
