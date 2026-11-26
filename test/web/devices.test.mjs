// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The microphone and the camera to choose (web/js/devices.js), as the app offers them:
// "System default" first, then the devices by name, and a chosen one that is away stays.
// Run: node --test test/web

import { test } from 'node:test';
import assert from 'node:assert/strict';

import { cameraConstraints, chosenDevices, deviceChoices, micConstraints } from '../../web/js/devices.js';

const devices = [
  { kind: 'audioinput', deviceId: 'default', label: 'Default - MacBook Microphone' },
  { kind: 'audioinput', deviceId: 'a1', label: 'MacBook Microphone' },
  { kind: 'audioinput', deviceId: 'a2', label: 'USB Headset' },
  { kind: 'audiooutput', deviceId: 'o1', label: 'Speakers' },
  { kind: 'videoinput', deviceId: 'v1', label: 'FaceTime HD Camera' },
];

test('the system default first, then the devices of that kind by their names', () => {
  const { choices, named } = deviceChoices(devices, 'audioinput');
  assert.deepEqual(choices, [{ id: '', name: 'System default' }, { id: 'a1', name: 'MacBook Microphone' }, { id: 'a2', name: 'USB Headset' }]);
  assert.equal(named, true);
  assert.deepEqual(deviceChoices(devices, 'videoinput').choices.map((c) => c.name), ['System default', 'FaceTime HD Camera']);
});

test('before the browser was allowed a device it tells no names', () => {
  const { choices, named } = deviceChoices([{ kind: 'videoinput', deviceId: 'x', label: '' }, { kind: 'videoinput', deviceId: 'y', label: '' }], 'videoinput');
  assert.equal(named, false);
  assert.deepEqual(choices.map((c) => c.name), ['System default', 'Camera 1', 'Camera 2']);
});

test('a chosen device that is away stays chosen, as "Not connected"', () => {
  const { choices } = deviceChoices(devices, 'audioinput', 'gone');
  assert.deepEqual(choices[choices.length - 1], { id: 'gone', name: 'Not connected' });
  assert.equal(deviceChoices(devices, 'audioinput', 'a2').choices.length, 3);
});

test('the chosen ones are asked for, the default asks for none', () => {
  chosenDevices.mic = '';
  chosenDevices.camera = '';
  assert.equal(micConstraints().deviceId, undefined);
  assert.deepEqual(cameraConstraints(), {});
  chosenDevices.mic = 'a2';
  chosenDevices.camera = 'v1';
  assert.deepEqual(micConstraints().deviceId, { ideal: 'a2' });
  assert.equal(micConstraints().echoCancellation, true);
  assert.deepEqual(cameraConstraints(), { deviceId: { ideal: 'v1' } });
  chosenDevices.mic = '';
  chosenDevices.camera = '';
});
