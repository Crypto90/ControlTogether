#!/usr/bin/env python3
"""
The controller press sounds (web/sounds/presses/): the others' button presses in a session, cut from real
recordings of controllers, CC0 from Freesound (web/sounds/presses/SOURCES.md lists each, as the shared sound
library's LICENCES.md does). Unlike the other sounds here these are recordings, not synthesized.

    python3 make_press_sounds.py [LIBRARY] [OUT_DIR]

LIBRARY is the CC0 sound library (default ~/ControlTogether-sounds; the recordings are its
effects/freesound/<id>-cp-<name>.ogg, fetched with its tools/freesound.py). OUT_DIR (default web/sounds/presses)
gets presses.mp3 (every click one after the other, mono, 48 kHz, 128 kbit/s) and presses.json:

    {"version": 1, "clips": [[start, length], ...] (seconds in presses.mp3),
     "sets": {"ps": {"face": {"down": [clip, ...], "up": [...]}, ...}, "xb": {...}}}

ps: DualSense and DualShock 4, xb: Xbox controllers. Kinds: face (Cross, Circle, Square, Triangle), dpad, shoulder
(L1, R1), trigger (L2, R2), stick (L3, R3), touchpad, system (Options, Create, PS). down: a press, up: its release.
How they are played (who, when, how loud) is web/js/presssounds.js and gui/include/pressrules.h.

Each recording: its clicks found (onsets), each cut from 3 ms before to its tail (at most MAX_LEN), the rumble of
hands and desks taken out and the top rolled off (warm, never shrill), each kind at its level. Needs numpy and
ffmpeg (with libmp3lame).
"""
import hashlib
import json
import os
import re
import subprocess
import sys
import wave

import numpy as np

SR = 48000
HERE = os.path.dirname(os.path.abspath(__file__))
LIB = sys.argv[1] if len(sys.argv) > 1 else os.path.expanduser('~/ControlTogether-sounds')
OUT = sys.argv[2] if len(sys.argv) > 2 else os.path.join(HERE, '..', '..', 'web', 'sounds', 'presses')
SRC = os.path.join(LIB, 'effects', 'freesound')

CHAIN = 'highpass=f=110:poles=2,lowpass=f=7200:poles=2,treble=g=-4:f=3200:t=s:w=0.7'
MAX_LEN = dict(face=0.14, dpad=0.12, shoulder=0.14, trigger=0.24, stick=0.14, touchpad=0.16, system=0.12)
# Peak level of each kind (dB); the setting and the rules go on top. A trigger is softer travel
LEVEL = dict(face=-6.0, dpad=-8.0, shoulder=-7.0, trigger=-9.0, stick=-8.0, touchpad=-6.0, system=-9.0)
KEEP = 6
PREFER = {'572971-cp-dualsense-fast': 14, '572973-cp-xbone-slow': 10, '572970-cp-xbone-fast': 8}
BRIGHT_DB = -12.0
KINDS = ['face', 'dpad', 'shoulder', 'trigger', 'stick', 'touchpad', 'system']

# (recording, set, kind, from s, to s, edges), by what each recording's author says it is and where its clicks are.
# Edges: 'pairs' (a click and a weaker one 40-260 ms after it: press and release), 'order' (the same, whichever is
# louder), 'loud' (loud clicks are presses, those 6-20 dB under them releases), 'down' (every click a press).
RECORDINGS = [
    # DualShock 4, one of each in the author's order: Cross, a trigger, the touchpad, Share, a stick, the d-pad
    ('569883-cp-ds4-tour', 'ps', 'face', 0.6, 1.0, 'order'),
    ('569883-cp-ds4-tour', 'ps', 'trigger', 2.2, 2.6, 'down'),
    ('569883-cp-ds4-tour', 'both', 'touchpad', 4.4, 4.7, 'order'),
    ('569883-cp-ds4-tour', 'both', 'system', 6.2, 6.6, 'order'),
    ('569883-cp-ds4-tour', 'ps', 'stick', 7.9, 8.3, 'order'),
    ('569883-cp-ds4-tour', 'ps', 'dpad', 9.7, 10.9, 'down'),
    # DualSense, PS3 and a PlayStation button
    ('572971-cp-dualsense-fast', 'ps', 'face', 0, 99, 'pairs'),
    ('876221-cp-ps3-face', 'ps', 'face', 0, 99, 'pairs'),
    ('876220-cp-ps3-trigger', 'ps', 'trigger', 0, 99, 'loud'),
    ('876219-cp-ps3-stick', 'ps', 'stick', 0, 99, 'loud'),
    ('344658-cp-ps-button', 'both', 'system', 0, 99, 'pairs'),
    # Xbox One and 360
    ('572973-cp-xbone-slow', 'xb', 'face', 0, 99, 'pairs'),
    ('572970-cp-xbone-fast', 'xb', 'face', 0, 99, 'pairs'),
    ('561011-cp-xbone-mashing', 'xb', 'face', 0, 99, 'pairs'),
    ('497115-cp-x360-a', 'xb', 'face', 0, 99, 'order'),
    ('497116-cp-x360-stick', 'xb', 'stick', 0, 99, 'order'),
    ('611108-cp-x360-all', 'xb', 'trigger', 0, 3.2, 'order'),
    ('611108-cp-x360-all', 'both', 'shoulder', 3.6, 8.0, 'order'),
    ('611108-cp-x360-all', 'xb', 'face', 8.5, 11.3, 'order'),
    # Any controller: a thick stick click, d-pad presses, a touchpad's click bar, buttons
    ('871190-cp-stick-thick', 'both', 'stick', 0, 99, 'order'),
    ('842542-cp-dpad-thock', 'both', 'dpad', 0, 99, 'pairs'),
    ('499076-cp-touchpad-bar', 'both', 'touchpad', 0, 7.3, 'pairs'),
    ('235536-cp-controller-buttons', 'both', 'face', 0, 99, 'pairs'),
]


def decode(name, chain):
    raw = subprocess.run(['ffmpeg', '-v', 'error', '-i', os.path.join(SRC, name + '.ogg'), '-af', chain, '-ac', '1',
                          '-ar', str(SR), '-f', 'f32le', '-'], check=True, capture_output=True).stdout
    return np.frombuffer(raw, dtype='<f4').astype(np.float64)


def energy_db(x, win):
    return 10 * np.log10(np.convolve(x * x, np.ones(win) / win, mode='same') + 1e-12)


def onsets(x):
    """Clicks: where the 2 ms energy jumps 9 dB over the 10 ms before it and 14 dB over the recording's quiet."""
    e = energy_db(x, int(0.002 * SR))
    live = e[e > -110]
    floor = float(np.percentile(live, 20)) if len(live) else -110.0
    hop = int(0.001 * SR)
    found, last = [], -10 ** 9
    for i in range(int(0.012 * SR), len(x) - hop, hop):
        before = np.max(e[i - int(0.012 * SR):i - int(0.002 * SR)])
        if e[i] > floor + 14 and e[i] > before + 9 and i - last > int(0.018 * SR):
            j = i
            while j > i - int(0.004 * SR) and e[j] > floor + 6:
                j -= hop // 4
            found.append(j)
            last = i
    out = []
    for n, s in enumerate(found):
        nxt = found[n + 1] if n + 1 < len(found) else len(x)
        seg = x[s:min(nxt, s + int(0.4 * SR))]
        peak = 20 * np.log10(np.max(np.abs(seg)) + 1e-12)
        out.append(dict(t=s / SR, peak=peak, snr=peak - floor))
    return out


def cut(x, t, nxt, kind, prev):
    start = max(0, int((t - 0.003) * SR))
    end = int(min(nxt - 0.002, t + MAX_LEN[kind]) * SR)
    if end - start < int(0.015 * SR) or (t - prev) < 0.03:
        return None
    seg = x[start:end].copy()
    peak = np.max(np.abs(seg))
    if peak <= 0 or peak > 1.5:
        return None
    k = int(0.002 * SR)
    env = np.convolve(np.abs(seg), np.ones(k) / k, mode='same')
    above = np.where(env > peak * 10 ** (-42 / 20))[0]
    if len(above):
        seg = seg[:above[-1] + k]
    n = len(seg)
    fade = np.ones(n)
    f0 = int(n * 0.65)
    fade[f0:] = np.linspace(1, 0, n - f0) ** 2
    fade[:int(0.001 * SR)] = np.linspace(0, 1, int(0.001 * SR))
    return seg * fade


def bright_db(x):
    n = min(len(x), 2048)
    spec = np.abs(np.fft.rfft(x[:n] * np.hanning(n), 4096)) ** 2
    f = np.fft.rfftfreq(4096, 1 / SR)
    return 10 * np.log10(np.sum(spec[f > 5000]) / (np.sum(spec) + 1e-18) + 1e-12)


def soften(x):
    """One-pole low-passes at 4.5 kHz until no more than BRIGHT_DB of the click lies above 5 kHz (3 at most)."""
    a = np.exp(-2 * np.pi * 4500 / SR)
    for _ in range(3):
        if bright_db(x) <= BRIGHT_DB:
            break
        y = np.empty_like(x)
        acc = 0.0
        for i, v in enumerate(x):
            acc = (1 - a) * v + a * acc
            y[i] = acc
        x = y
    return x


def licence_lines():
    """The library's licence lines of the recordings used, by file name."""
    lines = {}
    path = os.path.join(LIB, 'LICENCES.md')
    for line in open(path, encoding='utf-8'):
        m = re.match(r'\| effects/freesound/(\S+)\.ogg \| (.+?) \| (CC0 1\.0) \|', line)
        if m:
            lines[m.group(1)] = m.group(2)
    return lines


def main():
    found = {}
    for name, setname, kind, t0, t1, mode in RECORDINGS:
        x = decode(name, CHAIN)
        ons = onsets(decode(name, 'highpass=f=100'))
        inside = [o for o in ons if t0 <= o['t'] < t1 and o['snr'] >= 22]
        loudest = max((o['peak'] for o in inside), default=0)
        pressed = set()
        for i, o in enumerate(ons):
            if o not in inside:
                continue
            nxt = ons[i + 1]['t'] if i + 1 < len(ons) else len(x) / SR
            prev = ons[i - 1]['t'] if i else -1.0
            edge = 'down'
            after_press = i and (i - 1) in pressed and 0.04 <= o['t'] - prev <= 0.26
            if mode == 'pairs' and after_press and o['peak'] < ons[i - 1]['peak'] - 2:
                edge = 'up'
            elif mode == 'order' and after_press:
                edge = 'up'
            elif mode == 'loud':
                if o['peak'] < loudest - 20:
                    continue
                edge = 'down' if o['peak'] >= loudest - 6 else 'up'
            if edge == 'down':
                pressed.add(i)
            seg = cut(x, o['t'], nxt, kind, prev if edge == 'down' else -1.0)
            if seg is None:
                continue
            score = o['snr'] - (12 if o['peak'] > -0.3 else 0) + PREFER.get(name, 0)
            for s in (['ps', 'xb'] if setname == 'both' else [setname]):
                found.setdefault((s, kind, edge), []).append((score, name, round(o['t'], 3), seg))

    # The cleanest of each, at most KEEP, from as many recordings as there are; a click both sets use is one clip
    clips, clip_of, sets, used = [], {}, {}, set()
    for (s, kind, edge), hits in sorted(found.items()):
        hits.sort(key=lambda h: (-h[0], h[1], h[2]))
        recs = {h[1] for h in hits}
        chosen, per = [], {}
        for h in hits:
            if len(recs) == 1 or per.get(h[1], 0) < (KEEP + 1) // 2:
                chosen.append(h)
                per[h[1]] = per.get(h[1], 0) + 1
            if len(chosen) == KEEP:
                break
        ids = []
        for _, name, t, seg in chosen:
            key = (name, t, kind)
            if key not in clip_of:
                seg = soften(seg)
                clip_of[key] = len(clips)
                clips.append(seg / np.max(np.abs(seg)) * 10 ** (LEVEL[kind] / 20))
            ids.append(clip_of[key])
            used.add(name)
        sets.setdefault(s, {}).setdefault(kind, {})[edge] = ids

    # One file: 20 ms of quiet before each click, 40 ms after it
    pre, post = int(0.02 * SR), int(0.04 * SR)
    pieces, spans, pos = [], [], 0
    for c in clips:
        pieces += [np.zeros(pre), c, np.zeros(post)]
        spans.append([round((pos + pre) / SR, 5), round(len(c) / SR, 5)])
        pos += pre + len(c) + post
    pcm = (np.clip(np.concatenate(pieces + [np.zeros(int(0.1 * SR))]), -1, 1) * 32767).astype('<i2')
    os.makedirs(OUT, exist_ok=True)
    tmp = os.path.join(OUT, 'presses.wav')
    with wave.open(tmp, 'wb') as f:
        f.setnchannels(1)
        f.setsampwidth(2)
        f.setframerate(SR)
        f.writeframes(pcm.tobytes())
    subprocess.run(['ffmpeg', '-v', 'error', '-y', '-i', tmp, '-c:a', 'libmp3lame', '-b:a', '128k', '-map_metadata', '-1',
                    os.path.join(OUT, 'presses.mp3')], check=True)
    os.remove(tmp)
    ordered = {s: {k: sets[s][k] for k in KINDS if k in sets[s]} for s in ('ps', 'xb')}
    with open(os.path.join(OUT, 'presses.json'), 'w') as f:
        f.write(json.dumps(dict(version=1, clips=spans, sets=ordered), separators=(',', ':')) + '\n')

    lic = licence_lines()
    with open(os.path.join(OUT, 'SOURCES.md'), 'w', encoding='utf-8') as f:
        f.write('# Controller press sounds: sources\n\n'
                '`presses.mp3` is cut from these recordings by `scripts/sounds/make_press_sounds.py`. Each is in the\n'
                'public domain (Creative Commons 0 1.0) on Freesound, taken as Freesound\'s high-quality preview.\n'
                'Thanks to their authors.\n\n'
                '| File in the sound library | Recording | Licence | SHA-256 of the file |\n| --- | --- | --- | --- |\n')
        for name in sorted(used, key=lambda n: int(n.split('-')[0])):
            digest = hashlib.sha256(open(os.path.join(SRC, name + '.ogg'), 'rb').read()).hexdigest()[:16]
            f.write(f'| effects/freesound/{name}.ogg | {lic.get(name, "?")} | CC0 1.0 | {digest} |\n')
    print(f'{len(clips)} clips, {pos / SR:.1f} s, from {len(used)} recordings:',
          '; '.join(f'{s} ' + ', '.join(f'{k} {len(v.get("down", []))}/{len(v.get("up", []))}' for k, v in ordered[s].items())
                    for s in ordered))


if __name__ == '__main__':
    main()
