#!/usr/bin/env python3
"""
The emotes' sounds: one for each emote of a session (web/js/emotemotion.js).

Made like the alert sounds, with their instruments (make_alert_sounds.py), from scratch:
no samples, presets or other material, so they ship with the project. Each one follows its
emote's motion to the frame (the times below are the motion's), and each is its own:

  free pack
    gg         a short swish, a slam, then two arcade notes on G: "G-G"
    laugh      a pop, then a bouncy giggle that tumbles down with the face's hops
    fire       a match struck, a whoosh of flame catching, crackling embers
    heart      two warm heartbeats (lub-dub, lub-dub) with a soft bell on each
    wow        a slide whistle up and back down, stars glinting around it
    thumbs     a swoop up, a crisp click and a bright "ding" on the snap, a tap on the nod
    clap       four claps of a few hands, with a sparkle after the last
    shock      an electric jolt and a dramatic low stab, then a smaller jolt
  (the premium packs' sounds are private: promo/emotes/make_pack_sounds.py, docs/emotes.md)

    python3 make_emote_sounds.py OUT_DIR [pack/name ...]     (writes OUT_DIR/<pack>/<name>.wav)

48 kHz stereo 24-bit WAV, at -20 LUFS (quieter than the alerts: they play during the game),
peaks below -1.5 dBFS. Needs only numpy.
"""
import os
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from make_alert_sounds import (  # noqa: E402
    Mix, N, SR, brass, bubble_note, clap, confetti, crack, crystal, env_adsr, env_hit, eq, fade_tail, fm, glint,
    glock, heartbeat, hp, kick, lp, chain, lufs, marimba, noise, pop, pulse, rng, saw, sine, struck, svf, tick,
    tt, vibraphone, warm, whoosh, wood_tick, write_wav24, _norm, _arr, bell_db,
)

TARGET = -20.0


# ================================================================ small instruments

def arcade(f, dur=0.16, width=0.25):
    """A square-ish game tone with a quick vibrato tail."""
    t = tt(dur + 0.25)
    n = len(t)
    vib = 2 ** (18 * np.sin(2 * np.pi * 9 * np.maximum(t - 0.06, 0)) * np.clip((t - 0.06) / 0.1, 0, 1) / 1200)
    y = pulse(f * vib, n, width) * env_adsr(t, 0.002, 0.08, 0.6, dur, 0.06)
    return fade_tail(_norm(svf(y, 5200, 0.8)))


def slide_whistle(points, dur):
    """A slide whistle through (time, Hz) points: a pure tone, a little breath."""
    t = tt(dur + 0.12)
    n = len(t)
    ts = [p[0] for p in points]
    fs = [np.log(p[1]) for p in points]
    fr = np.exp(np.interp(t, ts, fs))
    vib = 2 ** (12 * np.sin(2 * np.pi * 6 * t) / 1200)
    y = sine(fr * vib, n) + 0.08 * sine(2 * fr * vib, n)
    air = svf(noise(n, rng(5)), 2500, 1.2, 'bp')
    e = env_adsr(t, 0.03, 0.2, 0.9, dur, 0.05)
    return fade_tail(_norm((y + 0.12 * air / (np.std(air) + 1e-9)) * e))


def zap(dur=0.22, f0=1800, f1=120, seed=0):
    """An electric jolt: a buzzing FM tone falling fast, with crackle."""
    t = tt(dur + 0.1)
    n = len(t)
    fr = f1 + (f0 - f1) * np.exp(-t / (dur * 0.3))
    y = fm(fr, n, 1.41, 6 * np.exp(-t / dur) + 1)
    y = np.sign(y) * np.abs(y) ** 0.5
    cr = eq(noise(n, rng(seed)), hp(2500)) * (np.random.default_rng(seed).random(n) > 0.985)
    e = env_hit(t, 0.001, dur * 0.45)
    return fade_tail(_norm(svf(y + 0.6 * cr, 6000, 0.7) * e))


def neon_on(m, seed=0):
    """The neon sign flickering on (with the picture: on, off, on, dim, on) and its glassy tink."""
    t = tt(0.75)
    n = len(t)
    gate = np.where(t < 0.06, 1.0, np.where(t < 0.1, 0.1, np.where(t < 0.16, 1.0, np.where(t < 0.2, 0.4, 1.0))))
    hum = saw(100, n) + 0.6 * saw(200.5, n)
    hum = svf(hum, 1800, 1.4, 'bp') + 0.3 * eq(noise(n, rng(seed)), chain(hp(4000), lp(9000)))
    hum = hum * gate * np.exp(-np.maximum(t - 0.2, 0) / 0.18) * np.clip(t / 0.002, 0, 1)
    m.add(_norm(hum), 0.0, 0, 0.16, send=0.1)
    for at in (0.0, 0.1, 0.2):
        m.add(tick(4200, 0.003, seed=seed + int(at * 100)), at, 0.1, 0.18)
    m.add(crystal(N('E7'), 0.5, seed=seed + 7), 0.2, 0.25, 0.22, send=0.35)


def shaker(d=0.07, seed=0):
    t = tt(0.25)
    n = len(t)
    y = eq(noise(n, rng(seed)), chain(hp(4500, 2), bell_db(7500, 3, 1))) * env_adsr(t, 0.015, d, 0.0, d, 0.02)
    return fade_tail(_norm(y))


def hiss(d=0.25, seed=0):
    t = tt(d + 0.1)
    n = len(t)
    y = eq(noise(n, rng(seed)), chain(hp(3500, 2), lp(11000))) * env_adsr(t, 0.02, d * 0.6, 0.3, d, 0.05)
    return fade_tail(_norm(y))


def kazoo(notes, step=0.13, seed=0):
    """A buzzy little horn: a nasal saw with a quick scoop on each note."""
    dur = step * len(notes)
    t = tt(dur + 0.15)
    n = len(t)
    fr = np.zeros(n)
    for i, f in enumerate(notes):
        a = n_at(i * step)
        fr[a:] = f
    scoop = 2 ** (-60 * np.exp(-((t % step) / 0.02)) / 1200)
    vib = 2 ** (20 * np.sin(2 * np.pi * 7 * t) / 1200)
    y = saw(fr * scoop * vib, n)
    y = svf(y, 1400, 2.5, 'bp') + 0.4 * svf(y, 2900, 3.0, 'bp')
    e = env_adsr(t, 0.01, 0.05, 0.85, dur, 0.04)
    return fade_tail(_norm(warm(y * e, 1.8)))


def n_at(s):
    return int(round(s * SR))


def growl(dur=0.6, seed=0):
    t = tt(dur + 0.1)
    n = len(t)
    f = 82 * (1 + 0.06 * np.sin(2 * np.pi * 23 * t))
    y = saw(f, n) + 0.5 * saw(f * 1.01, n)
    y = svf(y, 600 + 400 * np.sin(2 * np.pi * 3 * t) ** 2, 1.8)
    e = env_adsr(t, 0.03, 0.2, 0.75, dur, 0.06)
    return fade_tail(_norm(warm(y * e, 2.5)))


# ================================================================ chip and cartoon instruments

def chip(f, dur, duty=0.5, decay=0.06, sustain=0.85, slide=0.0, vib=0.0):
    """An old console's tone: a pulse wave, a quick hard envelope; a slide in semitones over its length, a
    vibrato in cents that comes in after a moment."""
    t = tt(dur + 0.03)
    n = len(t)
    fr = f * 2 ** (slide * np.clip(t / dur, 0, 1) / 12)
    fr = fr * 2 ** (vib * np.sin(2 * np.pi * 7 * t) * np.clip((t - 0.06) / 0.08, 0, 1) / 1200)
    y = pulse(fr, n, duty) * env_adsr(t, 0.002, decay, sustain, dur, 0.01)
    return fade_tail(_norm(svf(y, 9000, 0.7)))


def chip_glide(points, dur, duty=0.5, vib=0.0, vib_hz=6.0):
    """A chip tone through (time, Hz) points."""
    t = tt(dur + 0.03)
    n = len(t)
    fr = np.exp(np.interp(t, [p[0] for p in points], [np.log(p[1]) for p in points]))
    fr = fr * 2 ** (vib * np.sin(2 * np.pi * vib_hz * t) / 1200)
    y = pulse(fr, n, duty) * env_adsr(t, 0.004, 0.1, 0.8, dur, 0.02)
    return fade_tail(_norm(svf(y, 8000, 0.7)))


def chip_noise(dur, rate0=6000, rate1=None, d=0.08, seed=0):
    """The noise channel: random steps held at a rate (its pitch), which may sweep."""
    t = tt(dur)
    n = len(t)
    rate = rate0 if rate1 is None else rate0 * (rate1 / rate0) ** np.clip(t / dur, 0, 1)
    idx = np.floor(np.cumsum(_arr(rate, n) / SR)).astype(int)
    v = rng(seed).uniform(-1, 1, idx[-1] + 2)
    y = v[idx] * env_hit(t, 0.001, d)
    return fade_tail(_norm(y))


def arp(m, notes, at, step, pan=0.0, gain=0.3, duty=0.5, length=None, send=0.05):
    """Chip notes one after the other."""
    for i, name in enumerate(notes):
        m.add(chip(N(name), length or step * 0.9, duty), at + i * step, pan, gain, send=send)


def chirp(f0, f1, dur, vel=1.0):
    """A bird's tweet: a quick pure sweep."""
    t = tt(dur + 0.02)
    n = len(t)
    fr = f0 * (f1 / f0) ** np.clip(t / dur, 0, 1)
    y = (sine(fr, n) + 0.15 * sine(2 * fr, n)) * env_adsr(t, 0.004, dur * 0.5, 0.6, dur * 0.75, dur * 0.2)
    return fade_tail(_norm(y)) * vel


def boing(f0, f1, dur, wobble=0.07):
    """A spring: a sweep with a twangy wobble that dies away."""
    t = tt(dur + 0.05)
    n = len(t)
    fr = f0 * (f1 / f0) ** np.clip(t / dur, 0, 1) ** 0.6
    fr = fr * (1 + wobble * np.sin(2 * np.pi * 16 * t) * np.exp(-t / (dur * 0.6)))
    y = (sine(fr, n) + 0.35 * sine(2 * fr, n) + 0.1 * pulse(fr, n, 0.3)) * env_hit(t, 0.003, dur * 0.55)
    return fade_tail(_norm(y))


def critter(points, dur, f1=(700, 900), f2=(1800, 1300), breath=0.1, rough=0.0, seed=0):
    """A small cartoon animal's voice: a buzzy tone through two vowel formants that move over its length,
    its pitch through (time, Hz) points; `rough` growls it."""
    t = tt(dur + 0.06)
    n = len(t)
    fr = np.exp(np.interp(t, [p[0] for p in points], [np.log(p[1]) for p in points]))
    fr = fr * 2 ** (22 * np.sin(2 * np.pi * 6.5 * t) / 1200)
    src = saw(fr, n) + 0.5 * pulse(fr, n, 0.3)
    if rough:
        src = src * (1 - rough + rough * (0.5 + 0.5 * np.sign(np.sin(2 * np.pi * 32 * t))))
    p = np.clip(t / dur, 0, 1)
    a = svf(src, f1[0] + (f1[1] - f1[0]) * p, 2.8, 'bp')
    b = svf(src, f2[0] + (f2[1] - f2[0]) * p, 3.5, 'bp')
    air = svf(noise(n, rng(seed)), 3200, 0.9, 'bp')
    y = a + 0.6 * b
    y = y + breath * air / (np.std(air) + 1e-9) * (np.std(y) + 1e-9)
    e = env_adsr(t, 0.012, dur * 0.4, 0.75, dur, 0.035)
    return fade_tail(_norm(warm(y * e, 1.4)))


def puff_noise(dur=0.12, fc=1500, seed=0):
    """A huff of air."""
    t = tt(dur + 0.05)
    n = len(t)
    y = svf(noise(n, rng(seed)), fc, 1.2, 'bp') * env_adsr(t, 0.01, dur * 0.5, 0.3, dur * 0.6, dur * 0.3)
    return fade_tail(_norm(y))


def drip(f=1500, seed=0):
    """A drop falling into water: a quick upward plip."""
    t = tt(0.1)
    n = len(t)
    fr = f * (1 + 1.2 * np.clip(t / 0.03, 0, 1) ** 2)
    y = sine(fr, n) * env_hit(t, 0.001, 0.02)
    return fade_tail(_norm(y))


# ================================================================ free pack

def gg():
    m = Mix(1.5)
    m.add(whoosh(0.2, 900, 5000, 1.3, 2.2, 0.02, seed=1), 0.0, 0, 0.25, send=0.1)
    m.add(kick(0.85, 52, 160, 0.025, 0.14, 0.2, seed=2), 0.2, 0, 0.5)
    m.add(crack(seed=3), 0.2, 0, 0.14)
    m.add(arcade(N('G5'), 0.1), 0.22, -0.15, 0.42, send=0.25)
    m.add(arcade(N('G6'), 0.32), 0.36, 0.15, 0.42, send=0.3)
    m.add(arcade(N('D6'), 0.32, 0.4), 0.36, 0.0, 0.16, send=0.3)
    m.add(glint(0.5, seed=4), 0.25, 0, 0.12, send=0.2)
    return m.render('small', target=TARGET)


def laugh():
    m = Mix(1.6)
    m.add(pop(900, 300, 0.01, 0.03, seed=1), 0.0, 0, 0.35)
    # The face hops 2.6 times a second from 0.2 s: one "ha" on each landing, tumbling down
    notes = ['A5', 'F#5', 'E5', 'C#5', 'B4', 'A4']
    hop = 1 / (2 * 2.6)
    for i, name in enumerate(notes):
        v = 0.9 * (0.86 ** i)
        m.add(bubble_note(N(name), 0.09, bend=-1.5, bend_at=0.04), 0.2 + i * hop, (-0.2, 0.2)[i % 2], v, send=0.15)
    return m.render('small', target=TARGET)


def fire():
    m = Mix(1.7)
    m.add(struck(2600, 0.06, [(1.0, 1.0, 0.004), (1.9, 0.5, 0.003)], 0.7, knock=0.6, knock_lp=7000, seed=1), 0.0, 0.1, 0.3)
    m.add(whoosh(0.32, 300, 2400, 0.9, 1.6, 0.25, seed=2), 0.02, 0, 0.8, send=0.15)
    t = tt(1.5)
    roar = eq(noise(len(t), rng(3), 'pink'), chain(hp(60), lp(700, 2))) * env_adsr(t, 0.25, 0.4, 0.6, 1.1, 0.25)
    m.add(_norm(roar), 0.08, 0, 0.32)
    r = rng(4)
    for k in range(14):
        m.add(crack(seed=10 + k), 0.3 + r.uniform(0, 1.0), r.uniform(-0.7, 0.7), r.uniform(0.05, 0.14))
    return m.render('small', target=TARGET)


def heart():
    m = Mix(1.9)
    m.add(pop(700, 260, 0.012, 0.03, seed=1), 0.0, 0, 0.18)
    for at, vel in ((0.3, 1.0), (0.9, 0.9)):
        m.add(heartbeat(64, 0.09), at, 0, 0.65 * vel)
        m.add(heartbeat(56, 0.1), at + 0.18, 0, 0.5 * vel)
    m.add(vibraphone(N('A5'), 0.55, seed=2), 0.32, -0.2, 0.3, send=0.35)
    m.add(vibraphone(N('E6'), 0.5, seed=3), 0.32, 0.2, 0.22, send=0.35)
    m.add(vibraphone(N('C#6'), 0.55, seed=4), 0.92, 0.0, 0.3, send=0.35)
    m.add(vibraphone(N('A6'), 0.4, seed=5), 0.95, 0.15, 0.16, send=0.35)
    return m.render('room', target=TARGET)


def wow():
    m = Mix(1.4)
    m.add(slide_whistle([(0.0, 520), (0.18, 1500), (0.3, 1450), (0.62, 760)], 0.62), 0.0, 0, 0.6, send=0.2)
    m.add(glint(0.45, seed=1), 0.12, 0, 0.18, send=0.2)
    for i, name in enumerate(['E7', 'B6', 'G#7']):
        m.add(glock(N(name), 0.45, seed=2 + i), 0.13 + 0.05 * i, (-0.5, 0.5, 0.0)[i], 0.12, send=0.35)
    return m.render('small', target=TARGET)


def thumbs():
    m = Mix(1.5)
    t = tt(0.36)
    up = sine(300 * (3.2 ** np.clip(t / 0.34, 0, 1) ** 0.7), len(t)) * env_adsr(t, 0.03, 0.2, 0.8, 0.3, 0.04)
    m.add(_norm(fade_tail(up)) * 0.5, 0.0, -0.1, 0.35, send=0.1)
    m.add(wood_tick(2200, seed=1), 0.36, 0, 0.7)
    m.add(glock(N('E6'), 0.7, seed=2), 0.37, -0.1, 0.45, send=0.3)
    m.add(glock(N('B6'), 0.7, seed=3), 0.45, 0.1, 0.4, send=0.3)
    m.add(wood_tick(1500, seed=4), 0.98, 0, 0.35)
    return m.render('small', target=TARGET)


def clap_():
    m = Mix(1.6)
    r = rng(1)
    for k in range(4):
        at = 0.28 + k * 0.2
        for j in range(3):
            m.add(clap(0.9, seed=10 * k + j), at + r.uniform(-0.008, 0.012), r.uniform(-0.6, 0.6), 0.55 - 0.12 * j, send=0.3)
    m.add(glint(0.35, seed=5), 0.9, 0, 0.12, send=0.2)
    m.add(glock(N('C7'), 0.5, seed=6), 0.9, 0.3, 0.12, send=0.4)
    return m.render('room', target=TARGET)


def shock():
    m = Mix(1.6)
    m.add(zap(0.24, 2200, 140, seed=1), 0.03, 0, 0.6, send=0.15)
    for name in ('D3', 'G#3', 'D4'):
        m.add(brass(N(name), 0.38, 0.95, 0.012, 0.3, seed=int(N(name))), 0.05, 0, 0.32, send=0.3)
    m.add(kick(0.8, 44, 120, 0.03, 0.2, 0.1, seed=2), 0.05, 0, 0.45)
    m.add(zap(0.16, 1600, 200, seed=3), 0.85, 0.2, 0.38, send=0.15)
    return m.render('room', target=TARGET)


def trimmed(y, longest=2.4, floor_db=-58.0):
    """Ends where it has died away (no long bell tails in a game), at most `longest` seconds, faded."""
    level = np.max(np.abs(y), axis=1)
    loud = np.nonzero(level > 10 ** (floor_db / 20))[0]
    end = min(len(y), (loud[-1] + 1 if len(loud) else len(y)) + int(0.03 * SR), int(longest * SR))
    y = y[:end].copy()
    k = min(end, int(0.12 * SR))
    y[-k:] *= (np.cos(np.linspace(0, np.pi / 2, k)) ** 2)[:, None]
    return y


SOUNDS = {
    'free': {'gg': gg, 'laugh': laugh, 'fire': fire, 'heart': heart, 'wow': wow, 'thumbs': thumbs, 'clap': clap_,
             'shock': shock},
}

if __name__ == '__main__':
    out = sys.argv[1] if len(sys.argv) > 1 else '.'
    names = sys.argv[2:] or [f'{p}/{e}' for p in SOUNDS for e in SOUNDS[p]]
    for name in names:
        pack, emote = name.split('/') if '/' in name else ('free', name)
        os.makedirs(os.path.join(out, pack), exist_ok=True)
        y, gr = SOUNDS[pack][emote]()
        y = trimmed(y)
        write_wav24(os.path.join(out, pack, emote + '.wav'), y)
        print(f'{name:18s} {len(y) / SR:5.2f} s  {lufs(y):6.1f} LUFS  peak {20 * np.log10(np.max(np.abs(y))):5.1f} dBFS  '
              f'limiter {gr:4.1f} dB', flush=True)
