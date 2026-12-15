// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The device check of the browser page (web/js/devicecheck.js) against the app's
// (gui/src/devicecheck.cpp): the test chime has to be the app's chime, and the microphone's
// level has to be counted the way the app counts it.
//
// The chime is a recording (scripts/sounds/make_real_sounds.py): web/sounds/chime.flac, which the
// desktop takes into its resources (gui/res/resources.qrc), the phones into their web/ folder and the
// page loads. Its sides (the left alone, then the right, then both) are checked where it is made.
// Run: node --test test/web

import { test } from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

import { CHIME_STEPS_MS, CHIME_URL, MIC_GATE, levelOf } from '../../web/js/devicecheck.js';

const here = path.dirname(fileURLToPath(import.meta.url));
const root = path.join(here, '..', '..');

/** A FLAC file's STREAMINFO: its rate, channels, bits and length in frames. */
function streamInfo(bytes) {
  assert.equal(bytes.subarray(0, 4).toString('latin1'), 'fLaC');
  assert.equal(bytes[4] & 0x7f, 0, 'the first block is STREAMINFO');
  const s = bytes.subarray(8, 8 + 34);
  const rate = (s[10] << 12) | (s[11] << 4) | (s[12] >> 4);
  const channels = ((s[12] >> 1) & 0x07) + 1;
  const bits = (((s[12] & 0x01) << 4) | (s[13] >> 4)) + 1;
  const frames = (s[13] & 0x0f) * 2 ** 32 + ((s[14] << 24) >>> 0) + (s[15] << 16) + (s[16] << 8) + s[17];
  return { rate, channels, bits, frames };
}

test('the test chime is the app\'s recording, 3.2 s of 48 kHz stereo', () => {
  assert.ok(CHIME_URL.pathname.endsWith('/web/sounds/chime.flac'));
  const file = path.join(root, 'web', 'sounds', 'chime.flac');
  assert.deepEqual(streamInfo(fs.readFileSync(file)), { rate: 48000, channels: 2, bits: 16, frames: 3200 * 48 });
  assert.deepEqual(CHIME_STEPS_MS, [0, 850, 1700, 3200]);
  // The desktop plays the same file
  const qrc = fs.readFileSync(path.join(root, 'gui', 'res', 'resources.qrc'), 'utf8');
  assert.match(qrc, /<file alias="chime.flac">\.\.\/\.\.\/web\/sounds\/chime.flac<\/file>/);
});

test('the phones\' turn sounds are recordings too, 48 kHz stereo', () => {
  for (const name of ['turn-soon', 'turn-now']) {
    const info = streamInfo(fs.readFileSync(path.join(root, 'web', 'sounds', `${name}.flac`)));
    assert.equal(info.rate, 48000);
    assert.equal(info.channels, 2);
    assert.ok(info.frames > 48000 && info.frames < 3 * 48000, `${name}: ${info.frames} frames`);
  }
});

test('the microphone\'s level is counted as the app counts it', () => {
  // -60 dBFS to 0 dBFS onto 0 to 100; the app works on 16-bit samples, the page on -1 to 1
  assert.equal(levelOf(0), 0);
  assert.equal(levelOf(0.5 / 32768), 0);
  assert.equal(levelOf(1), 100);
  assert.equal(levelOf(2), 100);
  assert.equal(levelOf(0.001), 0);
  assert.equal(levelOf(0.01), 33);
  assert.equal(levelOf(0.1), 66);
  // The app's own gate, an RMS of 160 on 16 bits, is a little under 23 there (where the app draws its mark)
  assert.equal(levelOf(160 / 32768), 22);
  // The mark is where this page's voice chat starts to send
  assert.equal(MIC_GATE, 26);
  assert.ok(levelOf(0.006) >= MIC_GATE - 1);
});
