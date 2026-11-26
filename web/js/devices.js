// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The microphone and the camera the page opens, as the app lets them be chosen (Settings →
// Sound & Wi-Fi for the microphone, Voice & webcam → Camera): the system's default, or one of
// the devices the browser lists. A browser names its devices only once the page was allowed
// one of them; until then the list has the default only. The speakers stay the browser's or the
// system's: not every browser lets a page choose them.

/** Where the choices are kept in this browser. */
export const DEVICES_KEYS = { mic: 'psrpt.micDevice', camera: 'psrpt.cameraDevice' };

/** The chosen ones, by the browser's device id; '' is the system's default. The page sets them. */
export const chosenDevices = { mic: '', camera: '' };

/** The microphone as the voice chat and its test open it: the chosen one where it is there. */
export function micConstraints() {
  const audio = { echoCancellation: true, noiseSuppression: true, autoGainControl: true, channelCount: 1 };
  if (chosenDevices.mic) audio.deviceId = { ideal: chosenDevices.mic };
  return audio;
}

/** What a camera is asked for on top of its size: the chosen one where it is there. */
export function cameraConstraints() {
  return chosenDevices.camera ? { deviceId: { ideal: chosenDevices.camera } } : {};
}

/** Whether the browser lists its devices at all. */
export function canList() {
  return typeof navigator !== 'undefined' && !!(navigator.mediaDevices && navigator.mediaDevices.enumerateDevices);
}

/**
 * The choices for a list ('audioinput' or 'videoinput') as the app offers them: "System default"
 * first, then each device by its name; one chosen before that is not there right now stays in the
 * list as "Not connected", so that it is not taken away unasked.
 * @param {{kind: string, deviceId: string, label: string}[]} devices what enumerateDevices() gave
 * @returns {{choices: {id: string, name: string}[], named: boolean}} named: the browser told the names
 */
export function deviceChoices(devices, kind, chosen = '') {
  const found = (devices || []).filter((d) => d && d.kind === kind && d.deviceId
    // The browser's own entries for its default are "System default" here already
    && d.deviceId !== 'default' && d.deviceId !== 'communications');
  const word = kind === 'videoinput' ? 'Camera' : 'Microphone';
  const choices = [{ id: '', name: 'System default' }];
  found.forEach((d, i) => choices.push({ id: d.deviceId, name: (d.label || '').trim() || `${word} ${i + 1}` }));
  if (chosen && !found.some((d) => d.deviceId === chosen)) choices.push({ id: chosen, name: 'Not connected' });
  return { choices, named: found.some((d) => (d.label || '').trim().length > 0) };
}

/** The devices of one kind, or null where the browser does not list them. */
export async function listDevices() {
  if (!canList()) return null;
  try {
    return await navigator.mediaDevices.enumerateDevices();
  } catch (e) {
    return null;
  }
}
