// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Voice & webcam: the app's settings page of that name (gui/src/qml/settings/VoicePage.qml),
// with the same rows and words: taking part in the voice chat, starting muted, the others'
// volume, the microphone test with its mark, the speaker test, the webcam's picture size, the
// picture itself as the others would get it, whether it is on when a session starts, whether
// the others' webcams show, and "Leave me out of their streams", as the app's page has them.
// Between voice and webcam, the room's music: how loud the music the host shares plays, and
// whether it makes room while someone talks; and the friends' controllers: their button presses heard while
// the session shows everybody's controller, and how loud (the app has these under Sound & Wi-Fi).
// The microphone and the camera are chosen here where the browser lists them (the app chooses
// its microphone under Sound & Wi-Fi, which a browser does not have); the speakers stay the
// browser's or the system's. Nothing of the tests is sent anywhere.
//
// Before joining and during a session alike (the stream menu opens it).

import { DeviceCheck, MIC_GATE } from './devicecheck.js';
import { canList, chosenDevices, deviceChoices, listDevices } from './devices.js';
import { el, select, setOptions } from './dom.js';
import { icon } from './menu.js';
import { group, pill, row, segmented, slider, toggle } from './setparts.js';

const CAMERA_LINES = ['320 × 180, about 0.4 Mbit/s', '480 × 270, about 1 Mbit/s', '640 × 360, about 2.5 Mbit/s'];
const SIDES = ['', 'Playing on the left…', 'Playing on the right…', 'Playing on both…'];

export class VoiceDialog {
  /**
   * @param {HTMLDialogElement} dialog
   * @param {HTMLElement} body where everything but the title and "Close" goes
   * @param {object} h
   * @param {() => number} h.cameraSize the webcam's picture size, an index into CAMERA_SIZES
   * @param {(index: number) => void} h.onCameraSize
   * @param {() => boolean} h.playing a session is running: it has the devices
   * @param {() => {voice: boolean, startMuted: boolean, voiceVolume: number, showCams: boolean, noStreams: boolean, camOn: boolean, canVoice: boolean,
   *   musicVolume: number, musicDuck: boolean}} h.prefs
   * @param {(name: string, value: boolean|number|string) => void} h.onPref one of those changed, or
   *   'micDevice' / 'cameraDevice' (a device id, '' for the system's default)
   */
  constructor(dialog, body, h) {
    this.dialog = dialog;
    this.body = body;
    this.h = h;
    this.check = new DeviceCheck(() => this.refresh());
    dialog.addEventListener('close', () => this.check.stopAll());
    // A device plugged in or out while the window is open shows in the lists
    if (canList() && navigator.mediaDevices.addEventListener) {
      navigator.mediaDevices.addEventListener('devicechange', () => {
        if (this.dialog.open) this.listDevices();
      });
    }
    this.build();
  }

  show() {
    this.refresh();
    this.listDevices();
    if (this.dialog.showModal) this.dialog.showModal();
    else this.dialog.setAttribute('open', '');
  }

  build() {
    const check = this.check;

    // ---- voice chat
    this.micName = el('span', '', '');
    this.speakerName = el('span', '', 'The speakers or headphones your system plays on');
    const devices = el('div', 'set-devices');
    const line = (name, text) => {
      const l = el('div', 'set-device');
      l.append(icon(name, 16), text);
      return l;
    };
    devices.append(line('mic', this.micName), line('speaker', this.speakerName));

    // How loud the microphone hears you, with the mark from which the others hear you
    this.meter = el('span', 'set-meter');
    this.meter.setAttribute('role', 'progressbar');
    this.meter.setAttribute('aria-label', 'Microphone level');
    this.meter.setAttribute('aria-valuemin', '0');
    this.meter.setAttribute('aria-valuemax', '100');
    this.meterFill = el('span', 'set-meter-fill');
    const mark = el('span', 'set-meter-mark');
    mark.style.left = `calc(${MIC_GATE}% - 1px)`;
    this.meter.append(this.meterFill, mark);
    this.micButton = pill('ghost', 'Test', 'mic', () => (check.micTesting ? check.stopMic() : check.startMic()));
    this.micRow = row({ title: 'Microphone test', subtitle: ' ', controls: [this.meter, this.micButton] });

    // A chime on the left, then on the right, then on both
    this.speakerButton = pill('ghost', 'Play', 'speaker', () => check.playTestSound());
    this.speakerButton.setAttribute('aria-label', 'Play a test chime on the speakers');
    this.speakerRow = row({ title: 'Speaker test', subtitle: ' ', controls: [this.speakerButton] });

    const tip = el('div', 'set-tip');
    tip.append(icon('info', 15), el('span', '', 'Use headphones. If a friend hears themselves, their voice is coming out of your speakers into your microphone.'));

    // Whether to take part, how to start, and how loud the others are, as the app's first rows
    const prefs = this.h.prefs();
    this.voiceSwitch = toggle('Take part in the voice chat', prefs.voice, (on) => {
      this.h.onPref('voice', on);
      this.refresh();
    });
    this.voiceRow = row({ title: 'Take part in the voice chat', subtitle: 'The browser asks for your microphone when you join.', textMin: 180, switch: this.voiceSwitch });
    this.mutedSwitch = toggle('Start with my microphone muted', prefs.startMuted, (on) => this.h.onPref('startMuted', on));
    this.mutedRow = row({ title: 'Start with my microphone muted', subtitle: 'While you play, the stream menu mutes and unmutes you.', textMin: 180, switch: this.mutedSwitch });
    this.volumeSlider = slider('Volume of the others', { min: 0, max: 200, step: 5, value: prefs.voiceVolume, width: 190, valueWidth: 48, format: (v) => `${Math.round(v)} %` },
      (v) => this.h.onPref('voiceVolume', v));
    this.volumeRow = row({ title: 'Volume of the others', textMin: 140, controls: [this.volumeSlider] });

    // The microphone to use, where the browser lists its devices; the speakers are the browser's
    this.micSelect = select('ctl-select set-device-select', [['', 'System default']], (id) => {
      this.h.onPref('micDevice', id);
      this.listDevices();
    });
    this.micSelect.setAttribute('aria-label', 'Microphone');
    this.devicesRow = row({ title: 'Microphone and speakers', subtitle: ' ', controls: canList() ? [this.micSelect] : [] });
    const voice = group('Voice chat', [
      this.voiceRow, this.mutedRow, this.volumeRow, this.devicesRow,
      devices, this.micRow, this.speakerRow, tip,
    ]);

    // ---- the room's music, when the host shares some
    this.musicSlider = slider('Music volume', { min: 0, max: 100, step: 5, value: prefs.musicVolume, width: 190, valueWidth: 48, format: (v) => `${Math.round(v)} %` },
      (v) => {
        this.h.onPref('musicVolume', v);
        // Without music, nothing to lower
        this.duckRow.setEnabled(this.h.prefs().canVoice && v > 0);
      });
    this.musicRow = row({ title: 'Music volume', subtitle: 'When the host shares music with the room.', textMin: 140, controls: [this.musicSlider] });
    this.duckSwitch = toggle('Lower the music while someone talks', prefs.musicDuck, (on) => this.h.onPref('musicDuck', on));
    this.duckRow = row({ title: 'Lower the music while someone talks', subtitle: 'So you always hear your friends.', textMin: 180, switch: this.duckSwitch });
    const music = group('Music', [this.musicRow, this.duckRow]);

    // ---- the friends' controllers: their presses heard (presssounds.js), as the app's Sound & Wi-Fi has it
    this.pressSwitch = toggle('Hear their button presses', prefs.pressSounds, (on) => {
      this.h.onPref('pressSounds', on);
      this.pressVolumeRow.setEnabled(this.h.prefs().canVoice && on);
    });
    this.pressRow = row({ title: 'Hear their button presses',
      subtitle: 'While a session shows everybody\'s controller: each friend\'s presses, from where their controller is drawn, as if they sat next to you. Yours stay silent.',
      textMin: 180, switch: this.pressSwitch });
    this.pressSlider = slider('Volume of their button presses', { min: 0, max: 100, step: 5, value: prefs.pressVolume, width: 190, valueWidth: 48, format: (v) => `${Math.round(v)} %` },
      (v) => this.h.onPref('pressVolume', v));
    this.pressVolumeRow = row({ title: 'Volume', textMin: 90, controls: [this.pressSlider] });
    const presses = group('Friends\' controllers', [this.pressRow, this.pressVolumeRow]);

    // ---- webcam
    this.cameraSelect = select('ctl-select set-device-select', [['', 'System default']], (id) => {
      this.h.onPref('cameraDevice', id);
      // The picture shown is the one of the chosen camera
      if (check.cameraTesting) check.startCamera(this.h.cameraSize());
      this.listDevices();
    });
    this.cameraSelect.setAttribute('aria-label', 'Camera');
    this.cameraSelectRow = row({ title: 'Camera', subtitle: ' ', textMin: 120, controls: canList() ? [this.cameraSelect] : [] });
    this.sizeSeg = segmented('Picture size', ['Small', 'Medium', 'Large'], this.h.cameraSize(), (index) => {
      this.h.onCameraSize(index);
      // The picture shown is the one that would be sent
      if (check.cameraTesting) check.startCamera(index);
      this.refresh();
    });
    this.sizeRow = row({ title: 'Picture size', subtitle: ' ', textMin: 120, controls: [this.sizeSeg] });
    // The picture as the others would get it, before a session
    this.cameraButton = pill('ghost', 'Show', 'camera', () => (check.cameraTesting ? check.stopCamera() : check.startCamera(this.h.cameraSize())));
    this.cameraRow = row({ title: 'Your picture', subtitle: ' ', controls: [this.cameraButton] });
    // 16:9 like the picture that is sent, rounded like the webcam tiles in a session
    this.preview = el('div', 'set-preview');
    this.previewImage = el('img');
    this.previewImage.alt = 'Your webcam';
    this.previewWait = el('span', '', 'Starting the camera…');
    const frame = el('div', 'set-preview-frame');
    frame.append(this.previewImage, this.previewWait);
    this.preview.append(frame);
    this.camOnSwitch = toggle('Webcam on when a session starts', prefs.camOn, (on) => this.h.onPref('camOn', on));
    const camOnRow = row({ title: 'On when a session starts', subtitle: 'While you play, the stream menu switches it on and off.', textMin: 180, switch: this.camOnSwitch });
    this.camsSwitch = toggle('Show the other players\' webcams', prefs.showCams, (on) => this.h.onPref('showCams', on));
    const camsRow = row({ title: 'Show the other players\' webcams', textMin: 180, switch: this.camsSwitch });
    const webcam = group('Webcam', [this.cameraSelectRow, this.sizeRow, this.cameraRow, this.preview, camOnRow, camsRow]);

    this.streamsSwitch = toggle('Leave me out of their streams', prefs.noStreams, (on) => this.h.onPref('noStreams', on));
    const streams = group('When others go live', [row({
      title: 'Leave me out of their streams',
      subtitle: 'Your voice, webcam and name stay out of what the other players stream with the app or its OBS overlay. A recording of the app\'s window or of their computer\'s sound still has them. Players with an older version of the app do not know this yet.',
      textMin: 180,
      switch: this.streamsSwitch,
    })]);

    this.body.replaceChildren(voice, music, presses, webcam, streams);
    this.refresh();
  }

  /**
   * The microphones and cameras the browser lists, in the two lists; their names only once the
   * page was allowed one of them (a test, or joining with voice or webcam).
   */
  async listDevices() {
    const all = await listDevices();
    const fill = (s, row, kind, chosen, none) => {
      if (!all) {
        row.setSubtitle(none);
        return;
      }
      const { choices, named } = deviceChoices(all, kind, chosen);
      setOptions(s, choices.map((c) => [c.id, c.name]));
      s.value = chosen;
      return named;
    };
    const micNamed = fill(this.micSelect, this.devicesRow, 'audioinput', chosenDevices.mic,
      'The ones your browser uses: choose them in the browser, or in your system\'s sound settings.');
    const camNamed = fill(this.cameraSelect, this.cameraSelectRow, 'videoinput', chosenDevices.camera,
      'The one your browser uses: choose it in the browser, or in your system\'s settings.');
    if (!all) return;
    this.devicesRow.setSubtitle(micNamed ? 'The microphone the voice chat uses. The speakers are the ones your browser or your system plays on.'
      : 'The browser names its microphones once you allow one: test it below. The speakers are the ones your browser or your system plays on.');
    this.cameraSelectRow.setSubtitle(camNamed ? '' : 'The browser names its cameras once you allow one: show your picture below.');
  }

  refresh() {
    const check = this.check;
    const playing = this.h.playing();
    const prefs = this.h.prefs();
    this.voiceSwitch.checked = prefs.voice;
    this.voiceRow.setEnabled(prefs.canVoice);
    this.mutedRow.setEnabled(prefs.canVoice && prefs.voice);
    this.volumeRow.setEnabled(prefs.canVoice && prefs.voice);
    this.mutedSwitch.checked = prefs.startMuted;
    this.volumeSlider.set(prefs.voiceVolume);
    // The music plays wherever the page plays sound, also without the voice chat
    this.musicRow.setEnabled(prefs.canVoice);
    this.musicSlider.set(prefs.musicVolume);
    this.duckRow.setEnabled(prefs.canVoice && prefs.musicVolume > 0);
    this.duckSwitch.checked = prefs.musicDuck;
    // The presses play wherever the page plays sound
    this.pressRow.setEnabled(prefs.canVoice);
    this.pressSwitch.checked = prefs.pressSounds;
    this.pressVolumeRow.setEnabled(prefs.canVoice && prefs.pressSounds);
    this.pressSlider.set(prefs.pressVolume);
    this.camsSwitch.checked = prefs.showCams;
    this.camOnSwitch.checked = !!prefs.camOn;
    this.streamsSwitch.checked = prefs.noStreams;
    if (playing && (check.micTesting || check.speakerTesting || check.cameraTesting)) {
      check.stopAll();
      return;
    }

    // Allowed a device just now: the browser names them from now on
    if ((check.micName || check.cameraPicture) && !this.named) {
      this.named = true;
      this.listDevices();
    }
    this.micName.textContent = check.micName || 'The microphone your browser is set to use';
    this.micRow.setSubtitle(playing ? 'While you play, the stream menu shows how loud you are.'
      : check.micError ? `The microphone could not be opened: ${check.micError}`
        : check.micTesting ? (check.micLevel >= MIC_GATE ? 'Your friends hear this. Talk as you would while playing.'
          : 'Talk: from the mark on, your friends hear you.')
          : 'See how loud your microphone hears you. Nothing is sent.');
    this.meter.hidden = !check.micTesting;
    this.meter.setAttribute('aria-valuenow', String(check.micLevel));
    this.meterFill.style.width = check.micLevel > 0 ? `max(10px, ${check.micLevel}%)` : '0';
    this.meterFill.classList.toggle('heard', check.micLevel >= MIC_GATE);
    this.micButton.set('ghost', check.micTesting ? 'Stop' : 'Test', check.micTesting ? '' : 'mic');
    this.micButton.setAttribute('aria-label', check.micTesting ? 'Stop the microphone test' : 'Test the microphone');
    this.micButton.disabled = playing;

    this.speakerRow.setSubtitle(playing ? 'While you play, the game and your friends are the test.'
      : check.speakerError ? `The speakers could not be opened: ${check.speakerError}`
        : check.speakerTesting ? SIDES[check.speakerSide] || ''
          : 'A chime on the left, then on the right, then on both.');
    this.speakerButton.disabled = playing || check.speakerTesting;

    const size = this.h.cameraSize();
    this.sizeSeg.set(size);
    this.sizeRow.setSubtitle(CAMERA_LINES[size] || '');
    this.cameraRow.setSubtitle(playing ? 'While you play, the stream menu shows it.'
      : check.cameraError ? check.cameraError
        : check.cameraTesting ? 'As your friends see it, at the size chosen above.'
          : 'See your webcam before you play. Nothing is sent.');
    this.cameraButton.set('ghost', check.cameraTesting ? 'Hide' : 'Show', check.cameraTesting ? '' : 'camera');
    this.cameraButton.setAttribute('aria-label', check.cameraTesting ? 'Hide my webcam picture' : 'Show my webcam picture');
    this.cameraButton.disabled = playing;
    this.preview.hidden = !check.cameraTesting;
    if (check.cameraPicture && this.previewImage.src !== check.cameraPicture) this.previewImage.src = check.cameraPicture;
    this.previewImage.hidden = !check.cameraPicture;
    this.previewWait.hidden = !!check.cameraPicture;
  }
}
