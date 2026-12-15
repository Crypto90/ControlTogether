#!/usr/bin/env python3
"""
The app's own sounds on real recorded instruments (the user, 2026-12-15: "realistic instruments, no beeping, for
everything"): the alert sounds, the chat sound and the three scene loops in gui/res/sounds, and the small sounds
the apps play themselves in web/sounds: the speaker test's chime (Settings, all four apps) and the phones' two
turn sounds. Each keeps the idea and the tune of the synthesized sound it replaces (make_alert_sounds.py,
make_scene_music.py), played lower and warmer on recordings of real instruments from the project's sound library
(CC0; real_voices.py, README.md). The same rooms and loudness as before: the alerts -16 to -18 LUFS, the chat
-22, the loops -20 and seamless; each alert ends where the old one ended.

    python3 make_real_sounds.py OUT_DIR [name ...]          24-bit WAV masters, with their numbers
    python3 make_real_sounds.py --install [name ...]        16-bit FLAC (dithered) into gui/res/sounds, web/sounds

The intro film's sound (make_intro_sound.py, intro.flac) stays as it is, on the synthesized instruments.
"""
import os
import subprocess
import sys
import wave

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
import real_voices as V  # noqa: E402
import make_scene_music as M  # noqa: E402

E = V.E
N = E.N
SR = 48000

# the app's own sounds' lengths (gui/res/sounds): ours end with them, faded, as the looks' alerts do
LENGTH = {'chat': 0.64, 'follow': 2.23, 'subscribe': 3.18, 'resub': 3.39, 'giftsubs': 3.81, 'bits': 3.94, 'raid': 4.93,
          'channelpoints': 0.48, 'hypetrain': 4.18, 'poll': 1.25, 'prediction': 4.42, 'goal': 5.05, 'charity': 3.73,
          'shoutout': 1.58, 'adbreak': 1.58}


def cut(name):
    n = int(LENGTH[name] * 1.02 * 48000)
    return lambda out: E.fade_tail(out[:n].copy(), 220)


def chat():
    """A new chat message: two soft vibraphone notes falling (A, F sharp), two octaves below the app's."""
    m = E.Mix(0.6)
    m.add(V.note('vibes', N('A4'), 0.45, 0.3, 0.3, lp=2800), 0.004, -0.1, 0.5, send=0.12)
    m.add(V.note('vibes', N('F#4'), 0.4, 0.35, 0.3, lp=2800), 0.068, 0.1, 0.45, send=0.12)
    return m.render('small', post=cut('chat'), target=-22.0)


def follow():
    """Hel-lo: a friendly rising fifth on a marimba (G, D), an octave below the app's, a soft wooden tap first."""
    m = E.Mix(1.4)
    m.add(V.hit('wood', 'wood_click_pp', 0.35, 0.2, lp=2200), 0.0, 0.0, 0.16, send=0.12)
    m.add(V.note('marimba', N('G4'), 0.72, lp=2200, lp_order=3), 0.03, -0.18, 0.8, send=0.2)
    m.add(V.note('marimba', N('D5'), 0.9, lp=2200, lp_order=3), 0.145, 0.16, 1.0, send=0.2)
    m.add(V.note('marimba', N('G3'), 0.45, lp=2400), 0.145, -0.05, 0.42, send=0.15)
    m.add(V.note('marimba', N('D4'), 0.4, lp=2400), 0.152, 0.05, 0.34, send=0.15)
    return m.render('room', post=cut('follow'), target=-16.5)


def subscribe():
    """A celebration: a timpani and a frame drum, the strings' D major chord, a harp running up it, the
    vibraphone answering on top."""
    m = E.Mix(2.6)
    m.add(V.hit('timpani', 'Timpani1_Hit_v3', 0.8, ratio=73.4 / 89.4, lp=1500), 0.0, 0, 0.55)
    m.add(V.hit('frame-drum', 'HDrumL_Hit_', 0.75, 1.5, lp=1200), 0.0, 0, 0.35, send=0.2)
    m.add(V.note('bass-pizz', N('D2'), 0.8, 1.1, 0.2, lp=1500), 0.0, 0, 0.32)
    m.add(V.hit('kick', 'v5', 0.8, 1.0, lp=1500), 0.0, 0, 0.35)
    m.add(V.chord(lambda f, d: V.strings(f, 0.42, d, 0.6), [N(x) for x in ('D3', 'A3', 'F#4', 'A4', 'E5')], 1.5),
          0.0, 0, 0.32, send=0.35)
    for i, name in enumerate(['D4', 'F#4', 'A4', 'D5', 'F#5', 'A5']):
        m.add(V.note('harp', N(name), 0.62 + 0.05 * i, 1.6, 0.6, lp=3000), 0.02 + 0.085 * i, -0.5 + 0.2 * i, 0.42, send=0.3)
    at = 0.02 + 0.085 * 6
    for j, name in enumerate(['D4', 'F#4', 'A4', 'D5']):
        m.add(V.note('vibes', N(name), 0.6, 1.6, 0.8, lp=2800), at + 0.012 * j, -0.3 + 0.2 * j, 0.3, send=0.4)
    for k, name in enumerate(['A4', 'D5', 'F#5']):
        m.add(V.note('vibes', N(name), 0.35, 1.0, 0.6, lp=2600), at + 0.28 + 0.16 * k, 0.4 - 0.4 * k, 0.16, send=0.5)
    return m.render('hall', post=cut('subscribe'), target=-16.0)


def raid():
    """A crowd storms in: an ocean drum and a timpani roll rising, three timpani strokes coming closer, then the
    big hit: timpani and a deep frame drum, the horns and the tuba on a D major chord."""
    m = E.Mix(3.6)
    hit = 0.95
    m.add(V.swell('cymbal', hit, True, lp=3000), 0.0, 0, 0.32, send=0.3)
    roll = V.hit('timpani-roll', 'Timpani1_Roll_v3', 0.6, lp=1600)
    n = int(hit * 48000)
    roll = roll[:n] * (np.arange(min(n, len(roll))) / n) ** 2 if len(roll) >= n else roll
    m.add(roll, 0.0, 0, 0.35, send=0.3)
    for k, (at, v, p) in enumerate(((0.56, 0.45, -0.15), (0.71, 0.55, 0.15), (0.83, 0.7, 0.0))):
        m.add(V.hit('timpani', 'Timpani1_Hit_v3', v, ratio=84 / 89.4, lp=1500), at, p, 0.5, send=0.3)
    m.add(V.hit('timpani', 'Timpani1_Hit_v3', 1.0, ratio=73.4 / 89.4, lp=1500), hit, 0, 0.85, send=0.35)
    m.add(V.hit('frame-drum', 'HDrumL_Hit_', 0.95, 2.5, lp=1000), hit, 0, 0.45, send=0.3)
    m.add(V.hit('kick', 'v7', 1.0, 1.5, lp=1500), hit, 0, 0.5)
    m.add(V.hit('cymbal', 'hit_mp1', 0.8, 2.5, lp=3200, lp_order=3), hit, -0.1, 0.22, send=0.35)
    for name, inst, g, p in (('D2', 'tuba', 0.42, 0), ('A2', 'tuba', 0.3, -0.2), ('D3', 'horn', 0.36, 0.2),
                             ('A3', 'horn', 0.32, -0.3), ('D4', 'horn', 0.28, 0.3), ('F#4', 'horn', 0.24, 0)):
        m.add(V.note(inst, N(name), 0.85, 1.2, 0.6, lp=2600, onset=0.2), hit, p, g, send=0.45)
    m.add(V.hit('timpani', 'Timpani1_Hit_v3', 0.5, ratio=80 / 89.4, lp=1500), hit + 0.42, -0.2, 0.42, send=0.35)
    m.add(V.hit('timpani', 'Timpani1_Hit_v3', 0.62, ratio=76 / 89.4, lp=1500), hit + 0.56, 0.2, 0.5, send=0.35)
    return m.render('epic', post=cut('raid'), target=-15.5)


def resub():
    """Welcome back: the soft chord and its answer (E flat, then B flat) on an upright piano with the vibraphone's
    top notes, the strings under the second, a double bass's low B flat."""
    m = E.Mix(3.0)
    for i, name in enumerate(['Eb3', 'Bb3', 'D4', 'F4', 'G4']):
        m.add(V.note('piano', N(name), 0.5, 0.5, 0.3, lp=3200), 0.016 * i, -0.3 + 0.15 * i, 0.5, send=0.3)
    m.add(V.note('vibes', N('G4'), 0.6, 0.4, 0.4, lp=2800), 0.06, 0.15, 0.5, send=0.3)
    m.add(V.note('vibes', N('A4'), 0.5, 0.3, 0.3, lp=2800), 0.32, 0.2, 0.4, send=0.3)
    for i, name in enumerate(['Bb2', 'F3', 'D4', 'F4', 'C5']):
        m.add(V.note('piano', N(name), 0.55, 1.9, 0.6, lp=3200), 0.46 + 0.014 * i, -0.3 + 0.15 * i, 0.52, send=0.3)
    m.add(V.note('vibes', N('Bb4'), 0.7, 1.8, 0.8, lp=2800), 0.5, 0.1, 0.6, send=0.35)
    m.add(V.chord(lambda f, d: V.strings(f, 0.35, d, 0.8), [N('Bb3'), N('F4'), N('D5')], 1.5), 0.46, 0, 0.22, send=0.35)
    m.add(V.note('bass-pizz', N('Bb1'), 0.75, 1.6, 0.4, lp=1200), 0.46, 0, 0.3)
    return m.render('plate', post=cut('resub'), target=-16.5)


def giftsubs():
    """Presents: a ribbon's swish, a hand's soft slap on a drum, confetti (a shaker rolled), and the little tune
    (E, G sharp, B, E) on a harp two octaves below the music box, the strings holding E major."""
    m = E.Mix(2.4)
    m.add(E.move(V.swell('ocean', 0.16, True, lp=2400), -0.6, 0.6), 0.0, 0, 0.22, send=0.2)
    m.add(V.hit('conga', 'Quinto_HitFM', 0.6, 0.3, lp=2400), 0.16, 0, 0.32, send=0.2)
    m.add(V.hit('shaker', 'Roll_Fast', 0.4, 0.5, lp=3000, lp_order=3), 0.17, 0, 0.12, send=0.25)
    tune = [('E4', 0.20, -0.3), ('G#4', 0.265, 0.3), ('B4', 0.33, -0.25), ('E5', 0.395, 0.25),
            ('B4', 0.50, -0.2), ('G#4', 0.565, 0.2), ('B4', 0.68, -0.15), ('E5', 0.68, 0.15)]
    for i, (name, at, p) in enumerate(tune):
        m.add(V.note('harp', N(name), 0.7 if i < 6 else 0.8, 1.4, 0.6, lp=3000), at, p, 0.55, send=0.35)
        if i >= 6:
            m.add(V.note('vibes', N(name), 0.5, 1.4, 0.6, lp=2600), at + 0.01, p, 0.25, send=0.4)
    m.add(V.chord(lambda f, d: V.strings(f, 0.3, d, 0.7), [N('E3'), N('B3'), N('G#4')], 1.1), 0.2, 0, 0.16, send=0.3)
    return m.render('plate', post=cut('giftsubs'), target=-16.0)


def bits():
    """Gems lighting up: a harp swept up, two struck notes (C sharp, G sharp) on the vibraphone, hand chimes
    ringing above them, a few soft chime notes tumbling after."""
    m = E.Mix(1.8)
    for i, name in enumerate(['C#4', 'D#4', 'F4', 'G#4', 'A#4', 'C#5']):
        m.add(V.note('harp', N(name), 0.45 + 0.05 * i, 0.6, 0.3, lp=3000), 0.01 * i * 1.2, -0.5 + 0.2 * i, 0.3, send=0.2)
    m.add(V.note('chimes', N('G#4'), 0.7, 1.6, 0.8, lp=2600), 0.065, 0.25, 0.42, send=0.35)
    m.add(V.note('chimes', N('C#5'), 0.75, 1.6, 0.8, lp=2600), 0.075, -0.25, 0.42, send=0.35)
    m.add(V.note('chimes', N('F5'), 0.55, 1.4, 0.8, lp=2600), 0.16, 0.0, 0.26, send=0.4)
    m.add(V.note('vibes', N('C#4'), 0.7, 1.6, 0.8, lp=2600), 0.065, -0.1, 0.3, send=0.3)
    m.add(V.note('vibes', N('G#4'), 0.65, 1.6, 0.8, lp=2600), 0.065, 0.1, 0.26, send=0.3)
    r = E.rng(7)
    for k, name in enumerate(['C#5', 'D#5', 'F5', 'G#5', 'A#4', 'C#5']):
        m.add(V.note('vibes', N(name), 0.3, 0.8, 0.5, lp=2400), 0.3 + 0.09 * k + r.uniform(0, 0.02), r.uniform(-0.6, 0.6), 0.12, send=0.45)
    return m.render('plate', post=cut('bits'), target=-16.5)


def channelpoints():
    """Something happened in the game: a soft wooden click and two kalimba notes (F sharp, C sharp)."""
    m = E.Mix(0.9)
    m.add(V.hit('wood', 'wood_click_pp', 0.5, 0.15, lp=2600), 0.0, 0, 0.35, send=0.1)
    m.add(V.note('kalimba', N('F#4'), 0.6, 0.3, 0.2, lp=2800), 0.012, -0.1, 0.5, send=0.12)
    m.add(V.note('kalimba', N('C#5'), 0.55, 0.3, 0.2, lp=2800), 0.095, 0.15, 0.4, send=0.12)
    return m.render('small', post=cut('channelpoints'), target=-18.0)


def hypetrain():
    """All aboard: the snare's taps chugging faster with the bass drum, the double bass climbing, and the
    whistle: flutes and a clarinet on one chord, short and then long, a soft cymbal at the arrival."""
    m = E.Mix(3.2)
    beats, iv = [0.0], 0.205
    while beats[-1] + iv < 1.2:
        beats.append(beats[-1] + iv)
        iv *= 0.875
    for i, b in enumerate(beats):
        accent = i % 2 == 0
        m.add(V.hit('snare', 'taps', 0.6 if accent else 0.4, 0.25, lp=2600, lp_order=3), b, -0.22 if i % 2 else 0.22,
              0.5 if accent else 0.34, send=0.15)
        if accent:
            m.add(V.hit('kick', 'v3', 0.6, 0.4, lp=1500), b, 0, 0.32)
    scale = ['A2', 'B2', 'C#3', 'D3', 'E3', 'F#3', 'G#3']
    for k, b in enumerate(beats[::2]):
        m.add(V.note('bass-pizz', N(scale[min(k, 6)]), 0.7, 0.18, 0.1, lp=1400), b, 0, 0.32)
    m.add(V.swell('cymbal', 0.6, True, lp=3000), 0.65, 0, 0.12, send=0.2)
    chord = [('flute', 'F#4'), ('flute', 'A4'), ('clarinet', 'E4'), ('clarinet', 'C#5')]
    for inst, name in chord:
        m.add(V.note(inst, N(name), 0.6, 0.16, 0.08, lp=3000, onset=0.2), 1.25, 0, 0.3, send=0.35)
    m.add(V.hit('kick', 'v5', 0.8, 0.6, lp=1500), 1.25, 0, 0.35)
    for inst, name in chord:
        m.add(V.note(inst, N(name), 0.7, 0.85, 0.35, lp=3000, onset=0.2), 1.47, 0, 0.36, send=0.4)
    m.add(V.hit('cymbal', 'hit_pp1', 0.6, 1.8, lp=3200, lp_order=3), 1.47, 0, 0.12, send=0.2)
    return m.render('hall', post=cut('hypetrain'), target=-16.0)


def poll():
    """Three options, then a question: three soft wooden clicks, then a marimba's open fifth (C, G)."""
    m = E.Mix(1.4)
    for i, (ratio, p) in enumerate(((1.0, -0.55), (1.12, 0.0), (1.26, 0.55))):
        m.add(V.hit('wood', 'wood_click_pp', 0.5, 0.15, lp=2600, ratio=ratio), 0.07 * i, p, 0.3, send=0.15)
    m.add(V.note('marimba', N('C4'), 0.6, 0.4, 0.3, lp=2400, lp_order=3), 0.25, -0.1, 0.5, send=0.25)
    m.add(V.note('marimba', N('G4'), 0.7, 0.6, 0.4, lp=2400, lp_order=3), 0.37, 0.1, 0.55, send=0.25)
    return m.render('room', post=cut('poll'), target=-17.0)


def prediction():
    """What will happen? A cymbal swelling, a harp running up a whole-tone scale, the bowed vibraphone holding an
    augmented chord, two bowed notes hanging in the air, no answer yet."""
    m = E.Mix(2.6)
    m.add(V.swell('cymbal', 0.42, True, lp=3000), 0.0, 0, 0.3, send=0.45)
    for i, name in enumerate(['C4', 'D4', 'E4', 'F#4', 'G#4', 'A#4', 'C5']):
        m.add(V.note('harp', N(name), 0.55, 1.6, 0.8, lp=3000), 0.42 + 0.045 * i, -0.6 + 0.2 * i, 0.34, send=0.45)
    m.add(V.chord(lambda f, d: V.note('vibes-bowed', f, 0.5, d, 0.8, lp=2600, folded=True), [N(x) for x in ('C4', 'E4', 'G#4', 'C5')], 1.3),
          0.42, 0, 0.3, send=0.5)
    m.add(V.chord(lambda f, d: V.strings(f, 0.3, d, 0.8), [N(x) for x in ('C3', 'E3', 'G#3')], 1.3), 0.42, 0, 0.14, send=0.5)
    m.add(V.note('vibes-bowed', N('G#4'), 0.45, 1.0, 0.6, lp=2600, folded=True), 0.78, -0.35, 0.2, send=0.5)
    m.add(V.note('vibes-bowed', N('D5'), 0.45, 1.0, 0.6, lp=2600, folded=True), 0.86, 0.35, 0.18, send=0.5)
    return m.render('hall', post=cut('prediction'), target=-17.0)


def goal():
    """Target reached: a marimba running up like a bar filling, then the bass drum and the vibraphone's big
    chord (F, A, C, E, G) over a low F."""
    m = E.Mix(2.2)
    for k, name in enumerate(['F3', 'G3', 'A3', 'C4', 'D4', 'E4', 'F4', 'A4']):
        m.add(V.note('marimba', N(name), 0.4 + 0.04 * k, 0.3, 0.2, lp=2400, lp_order=3), 0.48 * (k / 8) ** 0.7,
              -0.4 + 0.8 * k / 7, 0.22, send=0.1)
    hit = 0.5
    m.add(V.hit('kick', 'v5', 0.7, 0.8, lp=1500), hit, 0, 0.32)
    for i, (name, v, p) in enumerate((('F4', 0.65, -0.3), ('A4', 0.7, -0.1), ('C5', 0.75, 0.1), ('E5', 0.75, 0.3), ('G5', 0.6, 0.0))):
        m.add(V.note('vibes', N(name), v, 2.4, 1.0, lp=2600), hit + 0.008 * i, p, 0.4, send=0.3)
    m.add(V.note('vibes', N('F3'), 0.55, 2.4, 1.0, lp=2400), hit, 0, 0.3, send=0.2)
    m.add(V.note('bass-pizz', N('F2'), 0.6, 1.6, 0.5, lp=1200), hit, 0, 0.22)
    return m.render('plate', post=cut('goal'), target=-16.5)


def charity():
    """Kindness: a heartbeat on a soft bass drum, twice, then a harp's warm F major rising over the strings."""
    m = E.Mix(3.0)
    m.add(V.hit('kick', 'v2', 0.55, 0.4, lp=900), 0.0, 0, 0.5)
    m.add(V.hit('kick', 'v2', 0.45, 0.4, lp=900, ratio=0.9), 0.17, 0, 0.4)
    for i, name in enumerate(['F3', 'C4', 'F4', 'A4', 'C5', 'E5']):
        m.add(V.note('harp', N(name), 0.6, 2.6, 0.8, lp=3000), 0.34 + 0.075 * i, -0.35 + 0.14 * i, 0.36, send=0.3)
    m.add(V.note('harp', N('A4'), 0.7, 2.2, 0.8, lp=3000), 0.34 + 0.075 * 6 + 0.06, 0.2, 0.32, send=0.32)
    m.add(V.chord(lambda f, d: V.strings(f, 0.35, d, 0.8), [N(x) for x in ('F3', 'C4', 'A4', 'E5')], 1.8), 0.34, 0, 0.2, send=0.35)
    return m.render('room', post=cut('charity'), target=-16.5)


def shoutout():
    """Hey, look over here: a swish, then two short stabs of the horns and the tuba (B flat, then E flat), the
    snare and the bass drum under the second."""
    m = E.Mix(1.8)
    m.add(E.move(V.swell('ocean', 0.13, True, lp=2600), -0.7, 0.0), 0.0, 0, 0.2, send=0.2)
    for name, p in (('Bb3', -0.25), ('D4', 0.0), ('F4', 0.25)):
        m.add(V.note('horn-stac', N(name), 0.8, lp=2800), 0.11, p, 0.3, send=0.25)
    m.add(V.note('tuba', N('Bb1'), 0.75, 0.12, 0.08, lp=1500, folded=True), 0.11, 0, 0.3)
    for name, p in (('Eb4', -0.25), ('G4', 0.0), ('Bb4', 0.25)):
        m.add(V.note('horn', N(name), 0.85, 0.55, 0.3, lp=2800, onset=0.2), 0.27, p, 0.3, send=0.3)
    m.add(V.note('tuba', N('Eb2'), 0.8, 0.55, 0.3, lp=1500, onset=0.2), 0.27, 0, 0.32)
    m.add(V.hit('snare', 'HitSN_v5', 0.6, 0.4, lp=3000, lp_order=3), 0.27, 0, 0.18, send=0.3)
    m.add(V.hit('kick', 'v5', 0.8, 0.6, lp=1500), 0.27, 0, 0.3)
    return m.render('room', post=cut('shoutout'), target=-16.0)


def adbreak():
    """A short break: two soft chords on an upright piano (A minor, then F), the record crackling, and the tape
    winding down, as the app's own."""
    m = E.Mix(2.4)
    for i, name in enumerate(['A2', 'E3', 'B3', 'C4', 'G4']):
        m.add(V.note('piano', N(name), 0.45, 1.2, 0.4, lp=3000), 0.02 * i, -0.3 + 0.15 * i, 0.32, send=0.25)
    for i, name in enumerate(['F2', 'C3', 'E3', 'A3', 'E4']):
        m.add(V.note('piano', N(name), 0.42, 1.3, 0.4, lp=3000), 0.42 + 0.02 * i, -0.3 + 0.15 * i, 0.3, send=0.25)
    m.add(E.vinyl(1.6, seed=20), 0.0, 0, 0.05)
    n = int(LENGTH['adbreak'] * 1.02 * 48000)
    return m.render('room', post=lambda st: E.fade_tail(E.tape_stop(E.lofi(st), 0.8, 0.75)[:n].copy(), 220), target=-17.0)


_ORIG = {}
EP_OCT = {'starting': -1, 'brb': 0, 'ending': 0}   # the electric piano's part: the tune (an octave down) or chords
_SCENE = ['starting']


def _patch_music():
    """The scene music's voices swapped for recordings (once per process): an upright piano, a plucked double
    bass, the vibraphone for the electric piano, a soft bass drum, the snare's cross-stick, its taps for the
    brush, a closed hi-hat, the strings for the pad, the vibraphone two octaves down for the bells."""
    if _ORIG:
        return
    o = _ORIG
    o.update(piano=M.piano, ep=M.ep, bass=M.soft_bass, kick=M.lofi_kick, rim=M.rim, brush=M.brush, hat=M.hat,
             glock=E.glock, pad=E.strings_pad)

    def piano(f, vel, dur, seed=0):
        g = V.matched('app-piano', lambda: V.note('piano', 261.6, 0.55, 1.2, 0.4, lp=3500), lambda: o['piano'](261.6, 0.55, 1.2, 0))
        return g * V.note('piano', f, vel, dur, 0.4, lp=3500)

    def ep(f, vel, dur):
        g = V.matched('app-ep', lambda: V.note('vibes', 440.0, 0.62, 1.0, 0.5, lp=2800), lambda: o['ep'](440.0, 0.62, 1.0))
        return g * V.note('vibes', f * 2 ** EP_OCT[_SCENE[0]], vel, dur, 0.5, lp=2800, folded=True)

    def bass(f, dur, vel=1.0):
        g = V.matched('app-bass', lambda: V.note('bass-pizz', 73.4, 0.8, 0.8, 0.15, lp=1400), lambda: o['bass'](73.4, 0.8))
        return g * V.note('bass-pizz', f, min(1.0, 0.8 * vel), dur, 0.15, lp=1400, folded=True)

    def kick(vel=0.8):
        g = V.matched('app-kick', lambda: V.hit('kick', 'v3', 0.8, 0.6, lp=1500), lambda: o['kick'](0.8))
        return g * V.hit('kick', 'v3|v5', vel, 0.6, lp=1500)

    def rim(vel=0.6, seed=0):
        g = V.matched('app-rim', lambda: V.hit('snare', 'stick', 0.6, 0.3, lp=2800, lp_order=3), lambda: o['rim'](0.6, 0))
        return g * V.hit('snare', 'stick', vel, 0.3, lp=2800, lp_order=3)

    def brush(vel=0.5, seed=0):
        g = V.matched('app-brush', lambda: V.hit('snare', 'taps', 0.5, 0.4, lp=2600, lp_order=3), lambda: o['brush'](0.5, 0))
        return g * V.hit('snare', 'taps', vel, 0.4, lp=2600, lp_order=3)

    def hat(vel=0.3, seed=0):
        g = V.matched('app-hat', lambda: V.hit('hihat', 'Close', 0.3, 0.12, lp=4200, lp_order=3), lambda: o['hat'](0.3, 0))
        return g * V.hit('hihat', 'Close|HitC_v1|HitC_v2', vel, 0.12, lp=4200, lp_order=3)

    def glock(f, vel=0.5, seed=0):
        g = V.matched('app-glock', lambda: V.note('vibes', 440.0, 0.5, 1.2, 0.6, lp=2600), lambda: o['glock'](1760.0, 0.5, 0))
        return g * V.note('vibes', f * 0.25, vel, 1.2, 0.6, lp=2600, folded=True)

    def pad(freqs, dur, attack=0.3, rel=0.8, cutoff=2200, seed=0):
        ref = [174.6, 220.0, 261.6]
        g = V.matched('app-pad', lambda: V.chord(lambda f, d: V.strings(f, 0.4, d, 0.8), ref, 2.0),
                      lambda: o['pad'](ref, 2.0, 0.7, 1.2, 1700, 0), sec=1.8)
        return g * V.chord(lambda f, d: V.strings(f, 0.4, d, rel), freqs, dur)

    M.piano, M.ep, M.soft_bass, M.lofi_kick, M.rim, M.brush, M.hat = piano, ep, bass, kick, rim, brush, hat
    E.glock, E.strings_pad = glock, pad
    d = list(M.drums.__defaults__)
    d[1] = rim  # drums(..., snare=rim, ...): the default was bound when it was defined
    M.drums.__defaults__ = tuple(d)


def music(scene):
    """A scene's loop as it is (the same chords, bass, tune and beat) on the recordings above; the record's
    crackle stays."""
    _patch_music()
    _SCENE[0] = scene
    seg, lp_ = M.TRACKS[scene]()
    return M.loop_master(seg)


SOUNDS = {'chat': chat, 'channelpoints': channelpoints, 'follow': follow, 'subscribe': subscribe, 'resub': resub,
          'giftsubs': giftsubs, 'bits': bits, 'raid': raid, 'hypetrain': hypetrain, 'poll': poll, 'prediction': prediction,
          'goal': goal, 'charity': charity, 'shoutout': shoutout, 'adbreak': adbreak,
          'music-starting': lambda: music('starting'), 'music-brb': lambda: music('brb'), 'music-ending': lambda: music('ending')}




# ---------------------------------------------------------------- the apps' small sounds (web/sounds)

#: When each part of the speaker test starts, in ms: left, right, both, the end (devicecheck.cpp, devicecheck.js,
#: the phones' ct_sound_speaker_steps: the same numbers)
CHIME_STEPS_MS = (0, 850, 1700, 3200)


def _small(parts, total_ms, target):
    """Notes placed as (seconds, mono samples, gain, pan, send) into a stereo sound of total_ms, a small room
    around those with a send, as loud as the old synthesized one (target LUFS) with its peaks below -3 dBFS, the
    last 60 ms faded."""
    m = E.Mix(total_ms / 1000)
    for at, y, gain, pan, send in parts:
        m.add(y, at, pan, gain, send=send)
    out = m.dry.copy()
    if np.any(m.send):
        wet = E.convolve(E.eq(m.send, E.chain(E.hp(200, 2), E.lp(8000, 1))), E.ir('small'))
        out += wet[:m.n] * 0.8
    n = int(round(total_ms * SR / 1000))
    out = E.eq(np.pad(out, ((0, max(0, n - len(out))), (0, 0)))[:n], E.hp(60, 2))
    out = out * 10 ** ((target - E.lufs(out)) / 20)
    out = out * min(1.0, 10 ** (-3 / 20) / (np.max(np.abs(out)) + 1e-12))
    return E.fade_tail(out, 60), 0.0


def chime():
    """The speaker test: a marimba on the left (G, C), then on the right (E, G), then both (a C major chord a
    little apart), the old chime's notes and timing on the real instrument, its top note an octave lower."""
    left, right = -1.0, 1.0
    mar = lambda name, v: V.note('marimba', N(name), v, 1.5, 0.5, lp=2600, lp_order=3)
    # the sides alone: no room for the first four, so nothing of the left is heard on the right
    parts = [(0.0, mar('G4', 0.7), 1.0, left, 0), (0.24, mar('C5', 0.7), 1.0, left, 0),
             (0.85, mar('E5', 0.7), 1.0, right, 0), (1.09, mar('G5', 0.7), 1.0, right, 0),
             (1.70, mar('C5', 0.5), 0.55, -0.5, 0.15), (1.74, mar('E5', 0.45), 0.5, 0.5, 0.15),
             (1.78, mar('G5', 0.45), 0.45, -0.2, 0.15), (1.82, mar('C4', 0.5), 0.5, 0.2, 0.15)]
    return _small(parts, CHIME_STEPS_MS[3], -20.6)


def turn_soon():
    """One's turn comes in half a minute: a calm rising fifth on the vibraphone (D, A) and the A once more,
    softer, as a reminder; an octave below the old one."""
    vib = lambda name, v, d: V.note('vibes', N(name), v, d, 0.6, lp=2600)
    parts = [(0.0, vib('D4', 0.55, 1.6), 0.9, -0.1, 0.12), (0.17, vib('A4', 0.6, 1.6), 1.0, 0.1, 0.12),
             (0.56, vib('A4', 0.35, 1.2), 0.4, 0.0, 0.12)]
    return _small(parts, 2200, -19.3)


def turn_now():
    """One's turn has come: a quick arpeggio up to the octave on the vibraphone (C, E, G, C), which rings on, the
    low C under its top; an octave below the old one."""
    vib = lambda name, v: V.note('vibes', N(name), v, 1.8, 0.6, lp=2600)
    parts = [(0.0, vib('C4', 0.5), 0.8, -0.2, 0.12), (0.085, vib('E4', 0.55), 0.85, -0.06, 0.12),
             (0.17, vib('G4', 0.6), 0.9, 0.06, 0.12), (0.255, vib('C5', 0.7), 1.0, 0.0, 0.12), (0.262, vib('C3', 0.45), 0.4, 0.0, 0.12)]
    return _small(parts, 2100, -20.7)


SMALL = {'chime': chime, 'turn-soon': turn_soon, 'turn-now': turn_now}


def write_wav24(path, y):
    pcm = np.round(np.clip(y, -1, 1 - 2 ** -23) * 2 ** 23).astype('<i4')
    raw = np.frombuffer(pcm.tobytes(), np.uint8).reshape(-1, 4)[:, :3].tobytes()
    with wave.open(path, 'wb') as w:
        w.setnchannels(2)
        w.setsampwidth(3)
        w.setframerate(SR)
        w.writeframes(raw)


def write_flac16(path, y, seed):
    """16-bit FLAC with a little dither (TPDF, its own seed: the same file every time), every sample kept."""
    r = np.random.default_rng(seed)
    d = (r.random(y.shape) - r.random(y.shape)) / 32768
    pcm = np.round(np.clip(y + d, -1, 1 - 2 ** -15) * 32767).astype('<i2')
    subprocess.run(['ffmpeg', '-v', 'error', '-y', '-f', 's16le', '-ar', str(SR), '-ac', '2', '-i', '-',
                    '-c:a', 'flac', '-compression_level', '12', '-map_metadata', '-1', '-fflags', '+bitexact',
                    '-flags:a', '+bitexact', path], input=pcm.tobytes(), check=True)


def where(name):
    if name in SMALL:
        return os.path.join(ROOT, 'web', 'sounds', name + '.flac')
    return os.path.join(ROOT, 'gui', 'res', 'sounds', name + '.flac')


def make(name):
    return (SMALL[name] if name in SMALL else SOUNDS[name])()


if __name__ == '__main__':
    a = sys.argv[1:]
    if not a:
        sys.exit(__doc__)
    install = a[0] == '--install'
    out = None if install else a[0]
    names = a[1:] or list(SOUNDS) + list(SMALL)
    if out:
        os.makedirs(out, exist_ok=True)
    for i, name in enumerate(names):
        y, gr = make(name)
        if install:
            write_flac16(where(name), y, 4000 + sum(map(ord, name)))
            path = where(name)
        else:
            path = os.path.join(out, name + '.wav')
            write_wav24(path, y)
        loop = name.startswith('music-')
        lu = E.lufs(np.tile(y, (2, 1))) if loop else E.lufs(y)
        extra = f'  seam {M.seam_check(y):.2f}' if loop else ''
        print(f'{name:15s} {len(y) / SR:6.2f} s  {lu:6.1f} LUFS  peak {20 * np.log10(np.max(np.abs(y))):5.1f} dBFS  '
              f'limiter {gr:4.1f} dB{extra}  -> {os.path.relpath(path, ROOT) if install else path}', flush=True)
