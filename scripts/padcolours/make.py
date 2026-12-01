#!/usr/bin/env python3
# SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
"""
The PS4's and the Xbox controller's free colours that are drawn from CryptoPad's own pictures
(docs/controller-skins.md): each one is a copy of a picture CryptoPad has (PS4 (blue), Xbox (white))
with the parts of its drawing coloured anew. The parts are found by their place in the drawing
(the n-th shape of base.svg), which the pictures have kept since CryptoPad drew them.

    python3 scripts/padcolours/make.py                 # writes every colour into this repository
    python3 scripts/padcolours/make.py --cryptopad DIR # and into CryptoPad's checkout (its static/, templates/)
    python3 scripts/padcolours/make.py --cryptopad DIR --no-local   # only into CryptoPad's
    python3 scripts/padcolours/make.py --list          # the folders, in the order the pickers show them

Writes, for each colour: the pictures (gui/res/overlay/cryptopad/static/images/<folder>/), CryptoPad's
page for OBS (templates/<folder>/index.html) and its style (static/<slug>-controller.css), and the
pictures the browser page draws with (web/pad/<folder>/). The lists of colours in the code are kept
by hand (gui/src/qml/controls/padshapes.js and the others named in docs/controller-skins.md).
"""

import argparse
import colorsys
import math
import random
import re
import shutil
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
CRYPTOPAD = ROOT / 'gui/res/overlay/cryptopad'
WEB_PAD = ROOT / 'web/pad'

TAG = re.compile(r'<(path|circle|g|rect|ellipse|polygon)\b([^>]*?)(/?)>')


# ---------------------------------------------------------------- colours

def rgb(h):
    h = h.lstrip('#')
    if len(h) == 3:
        h = ''.join(c * 2 for c in h)
    return tuple(int(h[i:i + 2], 16) / 255 for i in (0, 2, 4))


def hexc(c):
    return '#%02X%02X%02X' % tuple(max(0, min(255, round(v * 255))) for v in c)


def mix(a, b, t):
    a, b = rgb(a), rgb(b)
    return hexc(tuple(x + (y - x) * t for x, y in zip(a, b)))


def shade(h, f):
    """Lighter (f > 0, towards white) or darker (f < 0, towards black)."""
    return mix(h, '#FFFFFF', f) if f >= 0 else mix(h, '#000000', -f)


def lightness(h):
    return colorsys.rgb_to_hls(*rgb(h))[1]


# ---------------------------------------------------------------- an SVG and its parts

class Drawing:
    def __init__(self, text):
        self.text = text
        self.defs = []
        self.after = {}   # index -> markup put right after that shape

    def tags(self):
        return list(TAG.finditer(self.text))

    def set(self, index, **attrs):
        """Sets attributes of the index-th shape (fill, stroke, opacity, …); None takes one away."""
        m = self.tags()[index]
        a = m.group(2)
        for k, v in attrs.items():
            k = k.replace('_', '-')
            pat = re.compile(r'\s%s="[^"]*"' % re.escape(k))
            if v is None:
                a = pat.sub('', a)
            elif pat.search(a):
                a = pat.sub(' %s="%s"' % (k, v), a)
            else:
                a = a + ' %s="%s"' % (k, v)
        self.text = self.text[:m.start(2)] + a + self.text[m.end(2):]

    def attr(self, index, name):
        m = re.search(r'\s%s="([^"]*)"' % re.escape(name), self.tags()[index].group(2))
        return m.group(1) if m else None

    def children(self, index):
        """The shapes inside a group (its index and the ones up to its end)."""
        tags = self.tags()
        g = tags[index]
        if g.group(1) != 'g' or g.group(3) == '/':
            return []
        end = self.text.index('</g>', g.end())
        return [i for i, t in enumerate(tags) if g.end() <= t.start() < end]

    def put_after(self, index, markup):
        self.after.setdefault(index, []).append(markup)

    def result(self):
        text = self.text
        tags = self.tags()
        for index in sorted(self.after, reverse=True):
            t = tags[index]
            if t.group(3) == '/':
                at = t.end()
            else:
                # after the shape's end tag
                name = t.group(1)
                at = text.index('</%s>' % name, t.end()) + len('</%s>' % name)
            text = text[:at] + '\n    ' + '\n    '.join(self.after[index]) + text[at:]
        if self.defs:
            open_end = text.index('>', text.index('<svg')) + 1
            text = text[:open_end] + '\n    <defs>\n        ' + '\n        '.join(self.defs) + '\n    </defs>' + text[open_end:]
        return text


def paint(d, spec, ident):
    """A fill: '#RRGGBB', or a dict for a gradient ('stops', 'angle') or camouflage ('camo')."""
    if isinstance(spec, str):
        return spec
    if any('id="%s"' % ident in x for x in d.defs):
        return 'url(#%s)' % ident
    if 'stops' in spec:
        angle = math.radians(spec.get('angle', 90))
        x2, y2 = 0.5 + 0.5 * math.cos(angle), 0.5 + 0.5 * math.sin(angle)
        x1, y1 = 1 - x2, 1 - y2
        stops = ''.join('<stop offset="%s" stop-color="%s"/>' % (o, c) for o, c in spec['stops'])
        d.defs.append('<linearGradient id="%s" x1="%.3f" y1="%.3f" x2="%.3f" y2="%.3f">%s</linearGradient>'
                      % (ident, x1, y1, x2, y2, stops))
        return 'url(#%s)' % ident
    if 'camo' in spec:
        d.defs.append(camo_pattern(ident, spec))
        return 'url(#%s)' % ident
    raise ValueError(spec)


def blob(rnd, cx, cy, r, points=9, jitter=0.45):
    """A soft closed shape around (cx, cy): points on a wobbly circle, joined by smooth curves."""
    pts = []
    for i in range(points):
        a = 2 * math.pi * i / points + rnd.uniform(-0.25, 0.25)
        rr = r * (1 + rnd.uniform(-jitter, jitter))
        sx = 1.35 + rnd.uniform(-0.2, 0.2)   # camouflage runs a little wider than high
        pts.append((cx + math.cos(a) * rr * sx, cy + math.sin(a) * rr))
    n = len(pts)
    out = 'M%.1f %.1f' % pts[0]
    for i in range(n):
        p0, p1, p2, p3 = pts[i - 1], pts[i], pts[(i + 1) % n], pts[(i + 2) % n]
        c1 = (p1[0] + (p2[0] - p0[0]) / 6, p1[1] + (p2[1] - p0[1]) / 6)
        c2 = (p2[0] - (p3[0] - p1[0]) / 6, p2[1] - (p3[1] - p1[1]) / 6)
        out += 'C%.1f %.1f %.1f %.1f %.1f %.1f' % (c1 + c2 + p2)
    return out + 'Z'


def camo_pattern(ident, spec):
    """Camouflage: blobs of the colours after the first (the ground), seamless on a square tile."""
    rnd = random.Random(spec.get('seed', 7))
    size = spec.get('tile', 240)
    colours = spec['camo']
    shapes = ['<rect width="%d" height="%d" fill="%s"/>' % (size, size, colours[0])]
    for layer, colour in enumerate(colours[1:]):
        count = spec.get('count', 7)
        for _ in range(count):
            cx, cy = rnd.uniform(0, size), rnd.uniform(0, size)
            r = rnd.uniform(0.07, 0.15) * size * (1 - 0.15 * layer)
            path = blob(rnd, 0, 0, r)
            for ox in (-size, 0, size):
                for oy in (-size, 0, size):
                    x, y = cx + ox, cy + oy
                    if -r * 2 < x < size + r * 2 and -r * 2 < y < size + r * 2:
                        shapes.append('<path fill="%s" transform="translate(%.1f %.1f) rotate(%d)" d="%s"/>'
                                      % (colour, x, y, spec.get('turn', -18), path))
    return ('<pattern id="%s" width="%d" height="%d" patternUnits="userSpaceOnUse" patternTransform="rotate(%d)">%s</pattern>'
            % (ident, size, size, spec.get('turn', -18), ''.join(shapes)))


# ---------------------------------------------------------------- the PS4 (from "PS4 (blue)")

PS4_BODY = [16]                      # the shell
PS4_BODY_SOFT = [17, 50]             # the shell's sheen (6 %) and the speaker's (12 %)
PS4_WELLS = [18, 19, 21, 22]         # around the sticks
PS4_PADS = [25, 26]                  # under the d-pad and the face buttons
PS4_ARROWS = [27]                    # the d-pad's arrows
PS4_TEXT = [65, 68, 69]              # L2, R2, SHARE, OPTIONS
PS4_TOUCHPAD = [53]                  # the touchpad's face (dark on most)
PS4_TOUCHPAD_EDGE = [24]             # and its rim


def make_ps4(c):
    d = Drawing(read('PS4 (blue)', 'base.svg'))
    body = paint(d, c['body'], 'pc-body')
    for i in PS4_BODY + PS4_BODY_SOFT:
        d.set(i, fill=body)
    for i in PS4_WELLS:
        d.set(i, fill=paint(d, c.get('wells', c['body']), 'pc-wells'))
    for i in PS4_PADS:
        d.set(i, fill=paint(d, c.get('pads', c.get('wells', c['body'])), 'pc-pads'))
    for i in PS4_ARROWS:
        d.set(i, fill=c['arrows'])
    for i in PS4_TEXT:
        d.set(i, fill=c['text'])
    if 'touchpad' in c:
        for i in PS4_TOUCHPAD:
            d.set(i, fill=c['touchpad'])
        for i in PS4_TOUCHPAD_EDGE:
            d.set(i, fill=shade(c['touchpad'], -0.18))
    if 'opacity' in c:
        # see-through: the shell lets the stream behind show a little
        for i in PS4_BODY + PS4_WELLS + PS4_PADS:
            d.set(i, fill_opacity=c['opacity'])
    if 'gloss' in c:
        d.defs.append('<linearGradient id="pc-gloss" x1="0" y1="0" x2="0" y2="1">'
                      '<stop offset="0" stop-color="#FFFFFF" stop-opacity="%s"/>'
                      '<stop offset=".45" stop-color="#FFFFFF" stop-opacity="0"/></linearGradient>' % c['gloss'])
        d.put_after(16, '<path fill="url(#pc-gloss)" d="%s"/>' % d.attr(16, 'd'))
    if 'rim' in c:
        # a light edge all round the shell, as clear plastic catches the light
        d.put_after(16, '<path fill="none" stroke="%s" stroke-width="3" stroke-opacity=".7" d="%s"/>' % (c['rim'], d.attr(16, 'd')))
    return {'base.svg': d.result()}


# ---------------------------------------------------------------- the Xbox (from "Xbox (white)")

XB_BODY = [2]                        # the shell
XB_BODY_EDGE = [0]                   # a second shell under the first, seen only at its edges
XB_DPAD_RING = [4]                   # around the d-pad
XB_DPAD_WELL = [5]                   # under it
XB_DPAD = list(range(6, 19))         # the cross, in its own shades
XB_RINGS = [28, 31]                  # around the sticks (fill and stroke)
XB_BUMPERS = [41, 43]
XB_TOP = [39, 40, 42, 44, 45]        # the band with the guide button
XB_TRIGGERS = [49, 50, 51]           # the triggers (but the right one's outer half)
XB_FACE_WELLS = [33, 34, 35, 36, 37, 38, 52, 53]
# 47 and 48 are the guide button (its circle, and its X, one shape with the right trigger's outer half)

# Where the grips are: the lower ends of the handles, under a line from the shell's sides
XB_GRIPS = 'M0 330 L60 330 L270 640 L0 640 Z M750 330 L690 330 L480 640 L750 640 Z'


def recolour_greys(d, indices, dark, light):
    """Recolours shapes in their own shades of grey to shades between `dark` and `light`."""
    values = [lightness(d.attr(i, 'fill') or '#000000') for i in indices]
    lo, hi = min(values), max(values)
    for i, v in zip(indices, values):
        t = 0.5 if hi == lo else (v - lo) / (hi - lo)
        d.set(i, fill=mix(dark, light, t))


def make_xb(c):
    d = Drawing(read('Xbox (white)', 'base.svg'))
    body = paint(d, c['body'], 'pc-body')
    for i in XB_BODY:
        d.set(i, fill=body)
    for i in XB_BODY_EDGE:
        d.set(i, fill=paint(d, c.get('edge', c['body']), 'pc-edge'))
    if 'grips' in c:
        # the rubber grips wrap round the handles: a band along the shell's edge, low on each handle
        shell = d.attr(2, 'd')
        d.defs.append('<clipPath id="pc-shell"><path d="%s"/></clipPath>' % shell)
        d.defs.append('<clipPath id="pc-grips"><path d="%s"/></clipPath>' % XB_GRIPS)
        band = c.get('grip_width', 44)
        layers = ['<path fill="none" stroke="%s" stroke-width="%d" clip-path="url(#pc-grips)" d="%s"/>' % (c['grips'], band, shell)]
        if c.get('grip_dots'):
            d.defs.append('<pattern id="pc-dots" width="8" height="8" patternUnits="userSpaceOnUse" patternTransform="rotate(30)">'
                          '<circle cx="4" cy="4" r="1.4" fill="%s"/></pattern>' % c['grip_dots'])
            layers.append('<path fill="none" stroke="url(#pc-dots)" stroke-width="%d" clip-path="url(#pc-grips)" d="%s"/>' % (band, shell))
        d.put_after(2, '<g clip-path="url(#pc-shell)">%s</g>' % ''.join(layers))
    ring = c.get('ring', shade(c['plain'], -0.08) if 'plain' in c else '#DEDEDE')
    for i in XB_DPAD_RING:
        d.set(i, fill=paint(d, c.get('dpad_ring', ring), 'pc-dpadring'))
    for i in XB_DPAD_WELL:
        d.set(i, fill=c['dpad_well'] if 'dpad_well' in c else shade(ring, -0.06))
    if 'dpad' in c:
        recolour_greys(d, XB_DPAD, *c['dpad'])
    for i in XB_RINGS:
        edge = c['stick_ring_edge'] if 'stick_ring_edge' in c else shade(ring, -0.06)
        d.set(i, fill=paint(d, c.get('stick_ring', ring), 'pc-stickring'), stroke=edge)
    if 'bumpers' in c:
        for i in XB_BUMPERS:
            d.set(i, fill=c['bumpers'])
    if 'top' in c:
        recolour_greys(d, XB_TOP, *c['top'])
    if 'triggers' in c:
        recolour_greys(d, XB_TRIGGERS, *c['triggers'])
        # the right trigger's outer half is one shape with the guide button's X (48): the left one's
        # outer half, mirrored, goes over it
        d.put_after(51, '<path fill="%s" transform="matrix(-1 0 0 1 750 0)" d="%s"/>' % (d.attr(50, 'fill'), d.attr(50, 'd')))
    if 'face_wells' in c:
        recolour_greys(d, XB_FACE_WELLS, *c['face_wells'])
    files = {'base.svg': d.result()}
    if 'letters' in c:
        # the A B X Y letters in one colour (the Elite's), lighter while pressed
        abxy = read('Xbox (white)', 'abxy.svg')
        for colour in ('#FCEE21', '#C1272D', '#0071BC', '#39B54A'):
            abxy = re.sub(colour, c['letters'][0], abxy, flags=re.I)
        for colour in ('#FF8E43', '#C64AB5', '#3ED8D2', '#0311DE'):
            abxy = re.sub(colour, c['letters'][1], abxy, flags=re.I)
        files['abxy.svg'] = abxy
    return files


# ---------------------------------------------------------------- the colours

# In the order the pickers show them, after CryptoPad's own (black, white, blue, red, dracula)
COLOURS = {
    # PS4: the DualShock 4's own colours
    'PS4 (gold)': {'shape': 'ds4',
                   'body': {'angle': 70, 'stops': [(0, '#E9CF8E'), (.45, '#C9A257'), (1, '#9E7A35')]},
                   'wells': '#B08D4A', 'arrows': '#E2C885', 'text': '#F6E7BE', 'touchpad': '#A8853F', 'gloss': .18},
    'PS4 (silver)': {'shape': 'ds4',
                     'body': {'angle': 70, 'stops': [(0, '#EEF1F4'), (.5, '#C3C9D0'), (1, '#99A1AB')]},
                     'wells': '#AEB5BD', 'arrows': '#E4E8EC', 'text': '#FFFFFF', 'touchpad': '#9AA2AC', 'gloss': .22},
    'PS4 (rose gold)': {'shape': 'ds4',
                        'body': {'angle': 70, 'stops': [(0, '#F3CDBF'), (.5, '#DDA693'), (1, '#B97C69')]},
                        'wells': '#C99583', 'arrows': '#F1CABC', 'text': '#FFF0EA', 'touchpad': '#B98472', 'gloss': .2},
    'PS4 (midnight blue)': {'shape': 'ds4', 'body': '#1F2C4D', 'wells': '#18233F', 'arrows': '#34477A', 'text': '#6C80B3'},
    'PS4 (steel black)': {'shape': 'ds4',
                          'body': {'angle': 70, 'stops': [(0, '#4A4F57'), (.5, '#2E3238'), (1, '#1E2125')]},
                          'wells': '#23262B', 'arrows': '#5B616A', 'text': '#9AA1AB', 'gloss': .12},
    'PS4 (titanium blue)': {'shape': 'ds4',
                            'body': {'angle': 70, 'stops': [(0, '#6F8FB2'), (.5, '#48698C'), (1, '#304C69')]},
                            'wells': '#3A5875', 'arrows': '#7C9CBE', 'text': '#B4C8DD', 'gloss': .14},
    'PS4 (electric purple)': {'shape': 'ds4', 'body': '#6A2FB3', 'wells': '#55229A', 'arrows': '#8D5AD6', 'text': '#C2A6F0',
                              'opacity': .9, 'gloss': .2},
    'PS4 (sunset orange)': {'shape': 'ds4', 'body': '#EC7A2E', 'wells': '#D36522', 'arrows': '#F69A5C', 'text': '#FFD0AE'},
    'PS4 (green camouflage)': {'shape': 'ds4',
                               'body': {'camo': ['#56643A', '#3B4628', '#7B8650', '#2A311D', '#9A9662'], 'seed': 11, 'tile': 320, 'count': 6},
                               'wells': '#465230', 'arrows': '#7F8A56', 'text': '#B7BF92'},
    'PS4 (crystal)': {'shape': 'ds4',
                      'body': {'angle': 60, 'stops': [(0, '#E8F6FC'), (.5, '#B9DDED'), (1, '#8FC3DA')]},
                      'wells': '#A9D2E4', 'arrows': '#E3F3FA', 'text': '#FFFFFF', 'touchpad': '#9CC9DD', 'opacity': .62, 'gloss': .45,
                      'rim': '#FFFFFF'},

    # Xbox: the Xbox Wireless Controller's colours
    'Xbox (pulse red)': {'shape': 'xb', 'plain': '#C8102E', 'body': '#C8102E', 'ring': '#A80D26',
 'bumpers': '#A80D26', 'triggers': ('#8E0B20', '#B50E29')},
    'Xbox (shock blue)': {'shape': 'xb', 'plain': '#2D6FD1', 'body': '#2D6FD1', 'ring': '#2358A8',
 'bumpers': '#2358A8', 'triggers': ('#1D4B90', '#2A66BF')},
    'Xbox (electric volt)': {'shape': 'xb', 'plain': '#CCE82A', 'body': '#CCE82A', 'ring': '#B3CC22',
 'bumpers': '#B3CC22', 'triggers': ('#9DB31D', '#C2DC27')},
    'Xbox (deep pink)': {'shape': 'xb', 'plain': '#D8327A', 'body': '#D8327A', 'ring': '#B92766',
 'bumpers': '#B92766', 'triggers': ('#9E2157', '#CB2E72')},
    'Xbox (velocity green)': {'shape': 'xb', 'plain': '#1F9D55', 'body': '#1F9D55', 'ring': '#198446',
 'bumpers': '#198446', 'triggers': ('#14703B', '#1C9150')},
    'Xbox (astral purple)': {'shape': 'xb', 'plain': '#5B2DA8', 'body': '#5B2DA8', 'ring': '#4B248D',
 'bumpers': '#4B248D', 'triggers': ('#3E1E76', '#552AA0')},
    'Xbox (stellar shift)': {'shape': 'xb', 'plain': '#3C4FB8',
                             'body': {'angle': 35, 'stops': [(0, '#2BA6C9'), (.4, '#3C4FB8'), (.75, '#6A3BB0'), (1, '#9A3FA6')]},
                             'edge': '#3C4FB8', 'ring': '#2E3B8E', 'bumpers': '#2E3B8E', 'triggers': ('#262F72', '#3A49A6')},
    'Xbox (mineral camo)': {'shape': 'xb', 'plain': '#6F8794',
                            'body': {'camo': ['#7D93A0', '#56707F', '#A8B8C0', '#3E5462', '#C9A57A'], 'seed': 5, 'tile': 300, 'count': 6},
                            'edge': '#6F8794', 'ring': '#56707F', 'bumpers': '#3E5462', 'triggers': ('#33464F', '#4A6270')},
    'Xbox (arctic camo)': {'shape': 'xb', 'plain': '#DDE3E7',
                           'body': {'camo': ['#EEF1F3', '#C8D1D7', '#A2AFB8', '#FFFFFF', '#7D8C97'], 'seed': 3, 'tile': 300, 'count': 6},
                           'edge': '#E6EAED', 'ring': '#C8D1D7', 'bumpers': '#C8D1D7', 'triggers': ('#9DA9B1', '#C3CCD2')},
    # The Elite Series 2: black, steel d-pad and rings, rubber grips, the letters in grey
    'Xbox (elite series 2)': {'shape': 'xb', 'plain': '#1E1F21',
                              'body': {'angle': 80, 'stops': [(0, '#2A2B2E'), (1, '#18191B')]},
                              'edge': '#222326', 'ring': {'angle': 90, 'stops': [(0, '#8C9198'), (1, '#4E5258')]},
                              'stick_ring_edge': '#2B2D31', 'dpad_ring': '#2A2C30', 'dpad_well': '#202124',
                              'dpad': ('#5A5F66', '#C4C9CF'), 'grips': '#131416', 'grip_dots': '#26282B',
                              'bumpers': '#202124', 'triggers': ('#121314', '#26282B'), 'letters': ('#B9BEC4', '#F2F4F6')},
    'Xbox (elite core white)': {'shape': 'xb', 'plain': '#EDEDED', 'body': '#EDEDED', 'ring': '#DCDCDC',
                                'grips': '#1B1C1E', 'grip_dots': '#2C2E31'},
    'Xbox (elite core red)': {'shape': 'xb', 'plain': '#EDEDED', 'body': '#EDEDED', 'ring': '#DCDCDC',
                              'grips': '#C8102E', 'grip_dots': '#A50D26', 'bumpers': '#C8102E', 'triggers': ('#9E0C24', '#C8102E')},
    'Xbox (elite core blue)': {'shape': 'xb', 'plain': '#EDEDED', 'body': '#EDEDED', 'ring': '#DCDCDC',
                               'grips': '#1F5FBF', 'grip_dots': '#194E9E', 'bumpers': '#1F5FBF', 'triggers': ('#174A94', '#1F5FBF')},
}

TEMPLATE = {'ds4': 'PS4 (blue)', 'xb': 'Xbox (white)'}


def read(folder, name):
    return (CRYPTOPAD / 'static/images' / folder / name).read_text()


def slug(folder):
    return re.sub(r'[^a-z0-9]+', '-', folder.lower()).strip('-')


def write_colour(folder, spec, cryptopad_root, web_pad):
    template = TEMPLATE[spec['shape']]
    files = make_ps4(spec) if spec['shape'] == 'ds4' else make_xb(spec)
    images = cryptopad_root / 'static/images' / folder
    images.mkdir(parents=True, exist_ok=True)
    for src in sorted((CRYPTOPAD / 'static/images' / template).iterdir()):
        (images / src.name).write_text(files.get(src.name, src.read_text()))
    css = (CRYPTOPAD / 'static' / ('%s-controller.css' % slug(template))).read_text()
    (cryptopad_root / 'static' / ('%s-controller.css' % slug(folder))).write_text(css.replace('/%s/' % template, '/%s/' % folder))
    html = (CRYPTOPAD / 'templates' / template / 'index.html').read_text()
    html = html.replace('<title>%s Controller' % template, '<title>%s Controller' % folder)
    html = html.replace('%s-controller.css' % slug(template), '%s-controller.css' % slug(folder))
    (cryptopad_root / 'templates' / folder).mkdir(parents=True, exist_ok=True)
    (cryptopad_root / 'templates' / folder / 'index.html').write_text(html)
    if web_pad:
        out = web_pad / folder
        out.mkdir(parents=True, exist_ok=True)
        for src in sorted((WEB_PAD / template).iterdir()):
            (out / src.name).write_text(files.get(src.name, (images / src.name).read_text()))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--cryptopad', type=Path, help="CryptoPad's checkout: also write its static/ and templates/ there")
    ap.add_argument('--no-local', action='store_true', help="with --cryptopad: write only CryptoPad's, not this repository's")
    ap.add_argument('--list', action='store_true', help='print the folders and stop')
    ap.add_argument('--only', help='only the colours whose folder contains this')
    args = ap.parse_args()
    if args.list:
        print('\n'.join(COLOURS))
        return
    for folder, spec in COLOURS.items():
        if args.only and args.only not in folder:
            continue
        if not (args.no_local and args.cryptopad):
            write_colour(folder, spec, CRYPTOPAD, WEB_PAD)
        if args.cryptopad:
            write_colour(folder, spec, args.cryptopad, None)
        print(folder)


if __name__ == '__main__':
    sys.exit(main())
