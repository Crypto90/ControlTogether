# Sounds

The alert sounds, the chat sound, the music of the stream scenes and the sound of the intro
film are the project's own. They are synthesized from scratch by
`scripts/sounds/make_alert_sounds.py`, `scripts/sounds/make_scene_music.py` and
`scripts/sounds/make_intro_sound.py`: no samples, presets or other third-party material,
so they ship under the project's licence and are safe to use on a stream.

- `follow`, `subscribe`, `resub`, `giftsubs`, `bits`, `raid`, `channelpoints`, `hypetrain`,
  `poll`, `prediction`, `goal`, `charity`, `shoutout`, `adbreak`: one per kind of Twitch
  alert, each mastered to the same loudness (-16 LUFS, channel points -18), peaks below -1.5 dBFS.
- `chat`: a new chat message, quieter (-22 LUFS).
- `music-starting`, `music-brb`, `music-ending`: 16-bar loops for Starting soon, Be right back
  and Thanks for watching, -20 LUFS. They loop without a gap: the FLAC keeps the exact number
  of samples.
- `intro`: the music and the effects of the intro film (`gui/src/qml/intro`) in one piece that
  starts with the film, -18 LUFS. D major, 100 beats a minute; the film is timed to it, and
  the script reads the film's timing. The chat sound and the follow alert play in it where
  the film shows what they are for.

The emotes' sounds (web/sounds/emotes/<pack>/<id>.mp3, in the app's resources as
`:/sounds/emotes/...`, and played by the page and the phone and TV apps' display) are made the same way
by `scripts/sounds/make_emote_sounds.py`, -20 LUFS, each at most 2.4 seconds and timed to its emote's
motion (web/js/emotemotion.js); MP3 at 160 kbit/s, which every browser and the app read:
`ffmpeg -i gg.wav -c:a libmp3lame -b:a 160k -map_metadata -1 gg.mp3`.

The scripts write 48 kHz 24-bit WAV masters; the files here are 16-bit FLAC made from them
(dithered), for example with `flac --best -o follow.flac follow.wav` after a dithered
conversion to 16 bit.

The controller press sounds (web/sounds/presses/presses.mp3, in the app's resources as `:/sounds/presses/...`, played
by the app, the page, the phone and TV apps' display and the OBS overlay) are not synthesized: they are cut from real
recordings of controllers by `scripts/sounds/make_press_sounds.py`, each recording in the public domain (Creative
Commons 0 1.0) on Freesound. `web/sounds/presses/SOURCES.md` lists them, their authors and their checksums.
