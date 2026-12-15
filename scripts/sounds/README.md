# Sound generators

`make_real_sounds.py` makes the app's own sounds on recordings of real instruments: the Twitch alerts, the
chat sound and the music of the stream scenes (`gui/res/sounds`), and the small sounds the apps play
themselves (`web/sounds`): the speaker test's chime and the phones' two turn sounds. Each keeps the idea and
the tune of the synthesized sound it replaced, played lower and warmer (see `gui/res/sounds/NOTICE.md`).

    python3 make_real_sounds.py OUT_DIR [name ...]     24-bit WAV masters, with their loudness
    python3 make_real_sounds.py --install [name ...]   16-bit FLAC into gui/res/sounds and web/sounds

It plays the project's sound library with `real_voices.py`: recordings dedicated to the public domain (CC0),
kept outside the repository because of their size, at `~/ControlTogether-sounds` (or where `CT_SOUNDS`
says). The library's `LICENCES.md` lists every source; its `tools/get_libraries.py` fetches the instrument
libraries from GitHub, and its `tools/sampler.py` plays them (the note asked for, the nearest recorded note
and loudness, round-robins in turn). The instruments these sounds use come from:

- **VSCO 2 Community Edition** (Versilian Studios, https://github.com/sgossner/VSCO-2-CE, CC0): upright
  piano, harp, violin and cello sections, solo double bass, flute, clarinet, F horn, tuba, marimba,
  timpani, the wood percussion.
- **VCSL** (Versilian Community Sample Library, https://github.com/sgossner/VCSL, CC0): vibraphone (struck
  and bowed), hand chimes, kalimba, frame drum, conga, ocean drum, shaker, bass drum, snare drum, hi-hat,
  suspended cymbal.

The same calls in the same order make the same file, so one sound per process gives byte-identical files.

`make_alert_sounds.py`, `make_scene_music.py` and `make_intro_sound.py` are the synthesized originals. They
stay: the intro film's sound (`intro.flac`) is still made by `make_intro_sound.py` from the first one's
instruments and is not replaced, `make_real_sounds.py` plays the scene music's compositions from
`make_scene_music.py` and mixes with the first one's rooms and mastering, and the looks' generators use them.
They need only numpy; the intro script reads the film's timing from `gui/src/qml/intro/IntroFilm.qml`.

    python3 make_alert_sounds.py OUT_DIR [name ...]
    python3 make_scene_music.py OUT_DIR [name ...]
    python3 make_intro_sound.py OUT_DIR
    python3 make_emote_sounds.py OUT_DIR [pack/name ...]   (the emotes' sounds, OUT_DIR/<pack>/<name>.wav; then MP3, see NOTICE.md)
    python3 make_press_sounds.py [LIBRARY] [OUT_DIR]       (the controller press sounds: cut from CC0 recordings of the
                                                           shared sound library, not synthesized; web/sounds/presses/)
