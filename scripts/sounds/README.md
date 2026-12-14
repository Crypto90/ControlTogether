# Sound generators

`make_alert_sounds.py`, `make_scene_music.py` and `make_intro_sound.py` make every sound of the
app's Twitch alerts, its chat sound, the music of the stream scenes and the sound of the intro
film (see `gui/res/sounds/NOTICE.md`). They need only numpy. Keep them together: the music and
the intro scripts use the instruments of the first one, and the intro script reads the film's
timing from `gui/src/qml/intro/IntroFilm.qml`.

    python3 make_alert_sounds.py OUT_DIR [name ...]
    python3 make_scene_music.py OUT_DIR [name ...]
    python3 make_intro_sound.py OUT_DIR
    python3 make_emote_sounds.py OUT_DIR [pack/name ...]   (the emotes' sounds, OUT_DIR/<pack>/<name>.wav; then MP3, see NOTICE.md)

The alert sounds and the chat sound are made soft (`soft()` in `make_alert_sounds.py`,
2026-12-14: no high, piercing tones): the high voices' notes are folded down by octaves to A5
(880 Hz) at most, the noises lose everything above 1.8 kHz, and each mix gets a gentle EQ (low-passes
at 2.6 and 3.8 kHz, a small dip at 2.65 kHz) before it is mastered; every alert sound keeps the length
and the loudness of the sound as written. The voices themselves are unchanged, so the scene music,
the intro and the emotes' sounds, which do not use `soft()`, are as they were (the intro stays as it is: the
project's owner, 2026-12-14).

The files in `gui/res/sounds` are made from the 24-bit WAVs with

    ffmpeg -i NAME.wav -af aresample=osf=s16:dither_method=triangular -c:a flac -compression_level 12 NAME.flac

The phones' intro films (`mobile/intro/raw/*.mp4`) carry `intro.flac` as their sound: after a new
intro sound, put it into both films (`-map 0:v -map 1:a -c:v copy -c:a aac -b:a 112k`), or render them
again (`mobile/intro/README.md`).
