#!/usr/bin/env bash
# SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
#
# Makes what server/links/psrpt_room_preview.php draws a room link's preview with, into
# server/links/psrpt_room_preview/ (README.md next to the script, "The room's preview"):
#
#   base.png       1200 x 630, the design without the name (source.html#base)
#   avatar.png     the circle for the name's initial, without the letter, on nothing (source.html#avatar)
#   PlusJakartaSans-Title.ttf, PlusJakartaSans-Text.ttf
#                  the app's font (gui/res/fonts, SIL Open Font License, OFL.txt) at the two weights
#                  the picture needs, since GD draws only a font's default weight; only the characters
#                  it needs. The title at 800 (ExtraBold), as the design; the two lines below it at 710,
#                  which FreeType draws as dark as Chrome on a Mac draws the design's 600 (SemiBold),
#                  where the design was drawn and chosen
#   metrics.json   the advances and kerning of the design's weights (800 and 600), which GD does not
#                  know (it rounds advances to whole pixels and reads no kerning): the server places the
#                  letters by them, so that they stand where Chrome puts them (with the advances of
#                  the weight drawn, where it is another, to centre each letter on its place)
#
#   server/links/room-preview-source/render.sh                  all of them
#   server/links/room-preview-source/render.sh reference nico out.png
#                  the whole picture for "nico" as Chrome draws the design, to hold the server's against
#
# Needs Google Chrome and Python 3 with fontTools. After a change of the design, raise
# PSRPT_ROOM_PREVIEW_DESIGN in the script, so that chat apps fetch the new picture.

set -euo pipefail

here="$(cd "$(dirname "$0")" && pwd)"
out="$here/../psrpt_room_preview"
chrome="${CHROME:-/Applications/Google Chrome.app/Contents/MacOS/Google Chrome}"
python="${PYTHON:-python3}"
profile="$(mktemp -d)"
trap 'rm -rf "$profile"' EXIT

shoot() { # <hash> <width,height> <file> [transparent]
	local extra=()
	if [ "${4:-}" = transparent ]; then
		extra=(--default-background-color=00000000)
	fi
	"$chrome" --headless=new --disable-gpu --hide-scrollbars --allow-file-access-from-files --no-first-run \
		--user-data-dir="$profile" --force-device-scale-factor=1 --window-size="$2" ${extra[@]+"${extra[@]}"} \
		--virtual-time-budget=2000 --screenshot="$3" "file://$here/source.html#$1" 2>/dev/null
}

if [ "${1:-}" = reference ]; then
	shoot "room=$2" 1200,630 "$3"
	exit 0
fi

shoot base 1200,630 "$out/base.png"
shoot avatar 200,200 "$out/avatar.png" transparent

"$python" - "$here/../../../gui/res/fonts/PlusJakartaSans.ttf" "$out" <<'EOF'
import sys
from fontTools.ttLib import TTFont
from fontTools.varLib import instancer
from fontTools import subset
import json

source, out = sys.argv[1], sys.argv[2]
metrics = {}


def measure(font):
    # What GD does not know: each character's advance as the font has it (GD rounds it to whole pixels)
    # and the kerning of the pairs the picture can have (GD reads no GPOS), in font units
    cmap = font.getBestCmap()
    upem = font['head'].unitsPerEm
    advance = {chr(u): font['hmtx'][cmap[u]][0] for u in unicodes if u in cmap}
    names = {cmap[ord(c)]: c for c in "abcdefghijklmnopqrstuvwxyz0123456789-\u2019 J,."}
    kern = {}
    gpos = font['GPOS'].table
    lookups = set()
    for record in gpos.FeatureList.FeatureRecord:
        if record.FeatureTag == 'kern':
            lookups.update(record.Feature.LookupListIndex)
    for index in sorted(lookups):
        lookup = gpos.LookupList.Lookup[index]
        if lookup.LookupType != 2:
            continue
        for left, a in names.items():
            for right, b in names.items():
                if a + b in kern:
                    continue
                for sub in lookup.SubTable:
                    covered = sub.Coverage.glyphs
                    if left not in covered:
                        continue
                    value = None
                    if sub.Format == 1:
                        pairs = sub.PairSet[covered.index(left)].PairValueRecord
                        found = [p for p in pairs if p.SecondGlyph == right]
                        if not found:
                            continue
                        value = found[0].Value1
                    else:
                        c1 = sub.ClassDef1.classDefs.get(left, 0)
                        c2 = sub.ClassDef2.classDefs.get(right, 0)
                        value = sub.Class1Record[c1].Class2Record[c2].Value1
                    x = getattr(value, 'XAdvance', 0) if value is not None else 0
                    if x:
                        kern[a + b] = x
                    break
    return {'upem': upem, 'advance': advance, 'kern': kern}


# Printable ASCII and the typographic apostrophe of "’s room": room link names are a-z, 0-9 and "-"
unicodes = list(range(0x20, 0x7F)) + [0x2019]


def instance(weight):
    font = instancer.instantiateVariableFont(TTFont(source), {'wght': weight})
    options = subset.Options()
    options.layout_features = ['*']
    options.name_IDs = ['*']
    options.notdef_outline = True
    subsetter = subset.Subsetter(options)
    subsetter.populate(unicodes=unicodes)
    subsetter.subset(font)
    return font


# (the weight drawn, the design's weight its letters are spaced by, the name)
for drawn, spaced, name in ((800, 800, 'Title'), (710, 600, 'Text')):
    font = instance(drawn)
    font.save(f'{out}/PlusJakartaSans-{name}.ttf')
    metrics[name] = measure(instance(spaced))
    # The advances of the weight drawn, where it differs: a wider letter is centred on its place
    if drawn != spaced:
        metrics[name]['drawn'] = measure(font)['advance']

with open(f'{out}/metrics.json', 'w') as f:
    json.dump(metrics, f, separators=(',', ':'), sort_keys=True)
    f.write('\n')
EOF
cp "$here/../../../gui/res/fonts/OFL.txt" "$out/OFL.txt"
echo "made $(ls "$out")"
