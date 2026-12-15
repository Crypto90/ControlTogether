# Sounds

The alert sounds, the chat sound and the music of the stream scenes are played on recordings of real
instruments by `scripts/sounds/make_real_sounds.py` (see `scripts/sounds/README.md`). The recordings
come from two libraries dedicated to the public domain (CC0 1.0): VSCO 2 Community Edition and the
Versilian Community Sample Library (VCSL), both by Versilian Studios. CC0 asks for no credit and allows
any use, so these sounds ship under the project's licence and are safe to use on a stream. The intro
film's sound is the project's own as well, synthesized from scratch by
`scripts/sounds/make_intro_sound.py` (with the instruments of `make_alert_sounds.py`): no samples,
presets or other third-party material.

- `follow`, `subscribe`, `resub`, `giftsubs`, `bits`, `raid`, `channelpoints`, `hypetrain`,
  `poll`, `prediction`, `goal`, `charity`, `shoutout`, `adbreak`: one per kind of Twitch
  alert, each mastered to the same loudness (-16 LUFS, channel points -18), peaks below -1.5 dBFS.
- `chat`: a new chat message, quieter (-22 LUFS).
- `music-starting`, `music-brb`, `music-ending`: 16-bar loops for Starting soon, Be right back
  and Thanks for watching, -20 LUFS. They loop without a gap: the FLAC keeps the exact number
  of samples.
- `intro`: the music and the effects of the intro film (`gui/src/qml/intro`) in one piece that
  starts with the film, -18 LUFS. D major, 100 beats a minute; the film is timed to it, and
  the script reads the film's timing. The synthesized chat sound and follow alert of before play
  in it where the film shows what they are for.

The apps' own small sounds are in `web/sounds` (the page plays them from there, the desktop has them
in its resources, the phone and TV apps in their web/ folder), made the same way:

- `chime`: the speaker test in Settings, a marimba on the left, then on the right, then a chord on
  both (3.2 s; its parts start at 0, 850 and 1700 ms).
- `turn-soon`, `turn-now`: the phones' notes when one's turn comes in half a minute, and when it has come.

The emotes' sounds (web/sounds/emotes/<pack>/<id>.mp3, in the app's resources as
`:/sounds/emotes/...`, and played by the page and the phone and TV apps' display) are made
by `scripts/sounds/make_emote_sounds.py`, -20 LUFS, each at most 2.4 seconds and timed to its emote's
motion (web/js/emotemotion.js); MP3 at 160 kbit/s, which every browser and the app read:
`ffmpeg -i gg.wav -c:a libmp3lame -b:a 160k -map_metadata -1 gg.mp3`.

The scripts write 48 kHz 24-bit WAV masters; the files here are 16-bit FLAC made from them
(dithered): `make_real_sounds.py --install` writes them, as FFmpeg's FLAC at its highest compression.

The controller press sounds (web/sounds/presses/presses.mp3, in the app's resources as `:/sounds/presses/...`, played
by the app, the page, the phone and TV apps' display and the OBS overlay) are real controllers themselves: single presses
and releases cut by `scripts/sounds/make_press_sounds.py` from recordings in the public domain (CC0 1.0) on Freesound.
`web/sounds/presses/SOURCES.md` lists each recording, its author and a checksum.
