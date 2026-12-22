// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Where the upright picture's alert is drawn (stage.js, and alertslayer.js over the browser sources): at the top of
// the game, larger than on the wide one (this one is watched on a phone), but never so large that the chat would cover
// it (gui/src/qml/scenes/UprightStage.qml). The alerts' page is the wide one's, its card in the middle of 1920.

import { UPRIGHT_CHAT, UPRIGHT_TOP, UPRIGHT_W } from './uprightlayout.js';

/** Where it goes: {x, y, w, from}, from: the edge it slides in from behind. `lay`: uprightLayout()'s, `sceneUp`: instead of the game. */
export function alertAt(lay, sceneUp) {
  if (sceneUp) return { x: UPRIGHT_W / 2, y: UPRIGHT_TOP + 20, w: 860, from: 0 };
  return { x: lay.alert.x, y: lay.alert.y, w: lay.alert.w, from: lay.game.y };
}

/** Puts the card of `frame` (livealerts.html) there, cut off above `at.from` by `place`. */
export function placeAlertCard(place, frame, at) {
  place.style.top = `${at.from}px`;
  const doc = frame.contentDocument;
  const card = doc && doc.querySelector('.alert');
  if (!card) return;
  const room = UPRIGHT_CHAT - at.y;
  const scale = Math.max(0.6, Math.min(1.35, at.w / Math.max(1, card.offsetWidth), room / Math.max(1, card.offsetHeight)));
  frame.style.transform = `translate(${at.x - 960 * scale}px, ${at.y - at.from - card.offsetTop * scale}px) scale(${scale})`;
}
