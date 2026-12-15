"""
Real recorded voices for the app's sounds and the looks' (make_real_sounds.py; the looks' generators use them
too): the instruments and effects of the project's sound library, recordings dedicated to the public domain
(CC0), played by its sampler. See README.md here: where the library comes from and how to fetch it.

Every note is asked for at its true pitch. Low and warm: a gentle low-pass on each voice where the recording
carries string, key or breath noise high up; notes above a voice's warm register are folded down an octave.

matched() levels a recorded voice once to the synthesized voice it replaces (the RMS of one reference note),
so an approved balance stays when only the player changes.

Renders are byte-identical when the calls come in the same order (the sampler's round-robins and the matched
levels depend only on that): one sound or one look per process.
"""
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
LIBRARY = os.path.expanduser(os.environ.get('CT_SOUNDS') or '~/ControlTogether-sounds')
os.environ.setdefault('CT_SOUNDS', LIBRARY)
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(LIBRARY, 'tools'))
try:
    import sampler as S  # noqa: E402
except ImportError:
    sys.exit(f'The sound library is not at {LIBRARY} (its tools/sampler.py): see scripts/sounds/README.md, or set CT_SOUNDS.')
import make_alert_sounds as E  # noqa: E402

SR = 48000


def _filt(y, lp=None, hp=None, lp_order=2):
    if lp:
        y = E.eq(y, E.lp(lp, lp_order))
    if hp:
        y = E.eq(y, E.hp(hp, 2))
    return y


def fold(inst, f, ceil=None, floor=None):
    """f moved by whole octaves into the instrument's recorded range (and below ceil, above floor, MIDI)."""
    lo, hi = S.inst(inst).range(true_pitch=True)
    lo, hi = max(lo, floor or lo), min(hi, ceil or hi)
    m = 69 + 12 * np.log2(float(f) / 440.0)
    while m < lo - 0.5 and m + 12 <= hi + 0.5:
        m += 12
        f *= 2
    while m > hi + 0.5 and m - 12 >= lo - 0.5:
        m -= 12
        f /= 2
    return f


def speak(y, onset=0.2, pre=0.012):
    """A slow-speaking note (a flute's breath, a bow) started where it is heard: the recording from `pre`
    seconds before its envelope reaches `onset` of its first second's peak, faded in over that stretch, so a
    melody note sounds on its beat and not a breath late."""
    e = np.convolve(np.abs(y), np.ones(240) / 240, 'same')
    i = int(np.argmax(e > onset * e[:SR].max()))
    k = int(pre * SR)
    a = max(0, i - k)
    y = y[a:].copy()
    k = min(k, i - a, len(y))
    if k > 1:
        y[:k] *= np.sin(0.5 * np.pi * np.arange(k) / k) ** 2
    return y


def note(inst, f, vel=0.6, dur=None, release=0.3, lp=None, hp=None, max_shift=7, lp_order=2, folded=False, ceil=None,
         onset=None):
    """One note of a recorded instrument at f (Hz or a note name), mono. folded: moved by octaves into the
    instrument's range (and under ceil, a MIDI note) instead of failing outside it. onset: see speak()."""
    f = float(S.hz(f))
    if folded:
        f = fold(inst, f, ceil)
    y = S.inst(inst).note(f, vel=vel, dur=None if onset else dur, release=release, max_shift=max_shift, true_pitch=True)
    if onset:
        y = speak(y, onset)
        if dur is not None:
            n, d = int((dur + release) * SR), int(dur * SR)
            y = y[:n].copy()
            if len(y) > d:
                y[d:] *= np.linspace(1, 0, len(y) - d) ** 2
    return _filt(y, lp, hp, lp_order)


def hit(kit, match=None, vel=0.6, dur=None, lp=None, hp=None, ratio=1.0, lp_order=2):
    """One recorded percussion hit (an articulation by match), optionally retuned by ratio, mono."""
    y = S.kit(kit, match).hit(vel=vel, dur=dur)
    if abs(ratio - 1) > 1e-4:
        y = S._shift(y, ratio)
    return _filt(y, lp, hp, lp_order)


def effect(name, start=0.0, dur=None, fade=0.03, lp=None, hp=None):
    return _filt(S.effect(name, start, dur, fade), lp, hp)


def rms(y, sec=1.0):
    y = np.asarray(y, float)[:int(sec * SR)]
    if y.ndim == 2:
        y = y.mean(1)
    return float(np.sqrt(np.mean(y ** 2)) + 1e-12)


_GAIN = {}


def matched(key, real_ref, synth_ref, sec=1.0):
    """The gain that brings real_ref() to the loudness of synth_ref() (both called once, then remembered)."""
    if key not in _GAIN:
        _GAIN[key] = rms(synth_ref(), sec) / rms(real_ref(), sec)
    return _GAIN[key]


def chord(voice, freqs, *a, spread=0.8):
    """Several notes of a mono voice as one stereo chord, spread across the stereo field."""
    parts = [np.asarray(voice(f, *a), float) for f in freqs]
    n = max(len(p) for p in parts)
    out = np.zeros((n, 2))
    for i, p in enumerate(parts):
        p = p.mean(1) if p.ndim == 2 else p
        out[:len(p)] += E.pan(p, -spread / 2 + spread * i / max(1, len(parts) - 1))
    return out / np.sqrt(len(parts))


# ---------------------------------------------------------------- shared instruments

def strings(f, vel=0.45, dur=2.0, release=0.5, ceil=76):
    """A soft string section holding a note: the celli below G3, the violins from there up to ceil (MIDI,
    E5): higher notes are folded down an octave, where a section sounds warm."""
    while 69 + 12 * np.log2(f / 440.0) > ceil + 0.5:
        f /= 2
    if f < 190:
        return note('celli', f, vel, dur, release, lp=3000)
    # a violin section rings strongly at 3-4 kHz (its body): played as if muted, a steep low-pass
    return note('violins', f, vel, dur, release, lp=2600, lp_order=4)


def swell(kind='ocean', dur=1.0, up=True, lp=2600):
    """A real swish as stereo, rising (up) to its end or falling from its start.
    ocean: the beads of an ocean drum rolled across its head. cymbal: a suspended cymbal under soft mallets,
    its own crescendo (up: cut so that its loudest moment is the end) or a soft stroke dying away."""
    if kind == 'cymbal':
        if up:
            pick = 'cresc_1.5s' if dur <= 1.4 else 'cresc_2s' if dur <= 1.9 else 'cresc_4s'
            y = hit('cymbal', pick, 0.7, lp=lp, lp_order=3)
            e = np.convolve(np.abs(y), np.ones(480) / 480, 'same')
            top = int(np.argmax(e))
            n = int(dur * SR)
            y = y[max(0, top - n):top].copy()
            if len(y) < n:
                y = np.pad(y, (n - len(y), 0))
            k = int(0.05 * SR)
            y[:k] *= np.linspace(0, 1, k)
        else:
            y = hit('cymbal', 'hit_pp1', 0.6, dur, lp=lp, lp_order=3)
        return E.stereo(E._norm(E.fade_tail(y, 10)))
    y = hit('ocean-drum', None, 0.6, lp=lp, lp_order=4)
    n = int(dur * SR)
    if len(y) < n:
        y = np.pad(y, (0, n - len(y)))
    y = y[:n].copy()
    t = np.arange(n) / SR
    env = (t / dur) ** 2.2 if up else np.exp(-t / (dur * 0.35)) * np.clip(t / 0.01, 0, 1)
    y = E.fade_tail(y * env, 10)
    return E.stereo(E._norm(y))
