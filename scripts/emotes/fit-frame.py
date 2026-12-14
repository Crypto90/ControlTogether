#!/usr/bin/env python3
"""
Keeps the emotes inside their 128 x 128 frame (web/img/emotes/<pack>/<id>.svg). A sticker's white edge
and its shadow go past its drawing, and whatever passes the frame is cut off.

    python3 scripts/emotes/fit-frame.py --check            lists every emote that touches its frame
    python3 scripts/emotes/fit-frame.py FILE.svg ...       fits those: measures all they draw (shadow and
                                                           edge too) and wraps the drawing in a transform
                                                           that scales it into the frame and centres it

Draws with the app's own SVG renderer (build/appshot/appshot, see scripts/appshot) and needs Pillow.
The pictures made by a generator (make-pixel.py, make-comic.py, make-dice.py) are fitted in the
generator instead, so that running it again keeps them inside.
"""
import glob
import json
import os
import re
import subprocess
import sys
import tempfile

from PIL import Image

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..'))
APPSHOT = os.path.join(ROOT, 'build', 'appshot', 'appshot')
MARGIN = 3  # units of the 128 frame left free all round


def render(paths, cell, work):
    """Each picture in a cell of `cell` x `cell` on magenta (twice that in pixels); returns the image."""
    cols = 8
    rows = (len(paths) + cols - 1) // cols
    qml = os.path.join(work, 'frame.qml')
    with open(qml, 'w') as f:
        f.write('import QtQuick\nRectangle {\n property real t: 0\n color: "#ff00ff"\n Grid {\n  columns: %d; spacing: 0\n'
                '  Repeater {\n   model: %s\n   Image { width: %d; height: %d; sourceSize: Qt.size(%d, %d); source: modelData }\n'
                '  }\n }\n}\n' % (cols, json.dumps(['file://' + p for p in paths]), cell, cell, cell * 2, cell * 2))
    out = os.path.join(work, 'frame.png')
    env = dict(os.environ, FILMSHOT_SETTLE='600')
    subprocess.run([APPSHOT, qml, str(cols * cell), str(rows * cell), 'shot', out, '0'], check=True, env=env,
                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    return Image.open(out).convert('RGB')


def drawn(px, x0, y0, size):
    """The box of everything not magenta in one cell, in its pixels, or None."""
    xs, ys = [], []
    for y in range(y0, y0 + size):
        for x in range(x0, x0 + size):
            p = px[x, y]
            if not (p[0] > 243 and p[1] < 12 and p[2] > 243):
                xs.append(x - x0)
                ys.append(y - y0)
    return (min(xs), min(ys), max(xs) + 1, max(ys) + 1) if xs else None


def check(paths, work):
    im = render(paths, 128, work)
    px = im.load()
    c = im.size[0] // 8
    bad = []
    for i, p in enumerate(paths):
        x0, y0 = (i % 8) * c, (i // 8) * c
        edges = [px[x0 + k, y0] for k in range(c)] + [px[x0 + k, y0 + c - 1] for k in range(c)] + \
                [px[x0, y0 + k] for k in range(c)] + [px[x0 + c - 1, y0 + k] for k in range(c)]
        if any(not (q[0] > 243 and q[1] < 12 and q[2] > 243) for q in edges):
            bad.append(p)
    return bad


def fit(paths, work):
    # Drawn with a frame 40 units wider on every side, so that nothing is cut while measuring
    pad = 40
    big = 128 + 2 * pad
    copies = []
    for i, p in enumerate(paths):
        s = open(p).read()
        s = re.sub(r'viewBox="[^"]*"', f'viewBox="{-pad} {-pad} {big} {big}"', s, count=1)
        s = re.sub(r'width="128" height="128"', f'width="{big}" height="{big}"', s, count=1)
        q = os.path.join(work, f'{i}.svg')
        open(q, 'w').write(s)
        copies.append(q)
    im = render(copies, big, work)
    px = im.load()
    c = im.size[0] // 8
    unit = c / big
    for i, p in enumerate(paths):
        box = drawn(px, (i % 8) * c, (i // 8) * c, c)
        if not box:
            print(f'{p}: draws nothing?')
            continue
        x0, y0, x1, y1 = (v / unit - pad for v in box)
        w, h = x1 - x0, y1 - y0
        k = min(1.0, (128 - 2 * MARGIN) / w, (128 - 2 * MARGIN) / h)
        tx = 64 - k * (x0 + x1) / 2
        ty = 64 - k * (y0 + y1) / 2
        s = open(p).read()
        cut = s.index('</defs>') + len('</defs>')
        body = s[cut:s.rindex('</svg>')]
        s = s[:cut] + f'\n<g transform="translate({tx:.2f} {ty:.2f}) scale({k:.3f})">' + body + '</g>\n</svg>\n'
        open(p, 'w').write(s)
        print(f'{os.path.relpath(p, ROOT)}: {w:.0f} x {h:.0f} drawn, scaled {k:.3f}')


if __name__ == '__main__':
    with tempfile.TemporaryDirectory() as work:
        if sys.argv[1:] == ['--check']:
            every = sorted(glob.glob(os.path.join(ROOT, 'web', 'img', 'emotes', '*', '*.svg')))
            bad = check(every, work)
            for p in bad:
                print(os.path.relpath(p, ROOT))
            print(f'{len(every)} checked, {len(bad)} touch their frame')
            sys.exit(1 if bad else 0)
        fit([os.path.abspath(p) for p in sys.argv[1:]], work)
