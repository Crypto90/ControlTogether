#!/usr/bin/env python3
# SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
"""The shop's data for scripts/appshot/shop.qml, as the app has it once the looks server answered: the
server's list (looks, skins, emote packs, nameplates, entrances, sets), each look's pictures (its preview and
its shows: other scenes, background, alerts), and the emote packs and entrances read out of their signed files
(their emotes' and pieces' drawings as files, their motion as the app's own lists hold it). Out, in
build/shop-preview/ (never in the repository: the premium designs stay out of git):

    python3 scripts/appshot/shopdata.py [<list.json>]   the list as the server gave it (default: fetched now)

Reads (private, where this checkout has them): build/looks-server/psrpt_looks_data/*.jpg and bundles/*.jpg
(previews), build/looks-server/shows/ (promo/looks/shop_shows.py), build/looks-server/1.3.0/{emotes,
entrances,sets}/*.psrptemote|*.psrptentrance (the signed files the server hands out to anybody).
"""
import json
import os
import shutil
import struct
import subprocess
import sys
import urllib.request
import zlib

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
OUT = os.path.join(ROOT, 'build', 'shop-preview')
SERVER = os.path.join(ROOT, 'build', 'looks-server')
SIGNED = os.path.join(SERVER, '1.3.0')
API = 'https://gamernova.net/api/psrpt_looks.php?v=1'
SHOWS = ['lobby', 'brb', 'play', 'difficulties', 'ending', 'ground', 'alerts']


def unpack(path):
    """A signed file's JSON: its magic, a version, a 64-byte signature, then a length and qCompress'd JSON."""
    b = open(path, 'rb').read()
    body = b[4 + 1 + 64:]
    struct.unpack('>I', body[:4])
    return json.loads(zlib.decompress(body[4:]))


def main():
    if len(sys.argv) > 1:
        listed = json.load(open(sys.argv[1]))
    else:
        with urllib.request.urlopen(API, timeout=30) as r:
            listed = json.load(r)
    if os.path.isdir(OUT):
        shutil.rmtree(OUT)
    for d in ('looks', 'emotes', 'entrances'):
        os.makedirs(os.path.join(OUT, d))
    # Each look's pictures, by the names the app gives them (previewUrl, showUrls)
    for look in listed.get('looks', []):
        lid = look['id']
        for src in (os.path.join(SERVER, 'psrpt_looks_data', f'{lid}.jpg'), os.path.join(SERVER, 'bundles', f'{lid}.jpg')):
            if os.path.exists(src):
                shutil.copyfile(src, os.path.join(OUT, 'looks', f'{lid}.jpg'))
                break
        have = []
        for show in SHOWS:
            src = os.path.join(SERVER, 'shows', f'{lid}-{show}.jpg')
            if os.path.exists(src):
                shutil.copyfile(src, os.path.join(OUT, 'looks', f'{lid}-{show}.jpg'))
                have.append(show)
        look['shows'] = have
    # Emote packs: their data as the app's packData has it (no pictures, no sounds), their pictures as files
    packs = []
    for folder in ('emotes', 'sets'):
        for name in sorted(os.listdir(os.path.join(SIGNED, folder))):
            if not name.endswith('.psrptemote'):
                continue
            j = unpack(os.path.join(SIGNED, folder, name))
            os.makedirs(os.path.join(OUT, 'emotes', j['id']), exist_ok=True)
            for e in j['emotes']:
                with open(os.path.join(OUT, 'emotes', j['id'], f"{e['id']}.svg"), 'w') as f:
                    f.write(e.pop('svg'))
                e.pop('sound', None)
            packs.append(j)
    # Entrances: their data as the app's list has it, their pieces' drawings as files
    entrances = []
    for folder in ('entrances', 'sets'):
        for name in sorted(os.listdir(os.path.join(SIGNED, folder))):
            if not name.endswith('.psrptentrance'):
                continue
            j = unpack(os.path.join(SIGNED, folder, name))
            os.makedirs(os.path.join(OUT, 'entrances', j['id']), exist_ok=True)
            j['pieces'] = []
            for piece, svg in (j.pop('art', None) or {}).items():
                if isinstance(svg, str) and svg.lstrip().startswith('<svg'):
                    with open(os.path.join(OUT, 'entrances', j['id'], f'{piece}.svg'), 'w') as f:
                        f.write(svg)
                    j['pieces'].append(piece)
            j.pop('sound', None)
            j.pop('font', None)
            entrances.append(j)
    # What can be bought, as FriendsClient's giftCatalogue() gives it (the page's gift.js, the same entries: the
    # tests hold them alike), from the list as LiveSkins keeps it (a matching skin with its set's name, size, item)
    sets = {s['id']: s for s in listed.get('sets', [])}
    skins = []
    for s in listed.get('skins', []):
        set_ = sets.get(s.get('set', ''))
        skins.append(dict(s, **({'setName': set_['name'], 'setOf': set_['of'], 'setKofi': set_.get('kofi', '')} if set_ else {})))
    pieces = ([{'kind': 'plate', 'id': p['id'], 'name': p.get('name', ''), 'look': p.get('look', '') or ''} for p in listed.get('plates', [])]
              + [{'kind': 'emotes', 'id': p['id'], 'name': p.get('name', ''), 'look': p.get('look', '') or '', 'kofi': p.get('kofi', ''),
                  'earned': bool(p.get('earned'))} for p in listed.get('emotes', [])]
              + [{'kind': 'entrance', 'id': e['id'], 'name': e.get('name', ''), 'look': e.get('look', '') or '', 'kofi': e.get('kofi', ''),
                  'earned': bool(e.get('earned'))} for e in listed.get('entrances', []) if e['id'] != 'hello'])
    looks = [{'id': l['id'], 'name': l['name'], 'kofi': l.get('kofi', ''), 'earned': bool(l.get('earned')), 'skin': l.get('skin', '')}
             for l in listed.get('looks', [])]
    script = ("import { catalogue } from './web/js/friends/gift.js';"
              "let s = ''; process.stdin.on('data', (d) => { s += d; }).on('end', () => {"
              " const a = JSON.parse(s); process.stdout.write(JSON.stringify(catalogue({ looks: a.looks, skins: a.skins }, a.pieces))); });")
    items = json.loads(subprocess.run(['node', '--experimental-default-type=module', '--input-type=module', '-e', script], cwd=ROOT,
                                      input=json.dumps({'looks': looks, 'skins': skins, 'pieces': pieces}), capture_output=True, text=True,
                                      check=True).stdout)
    json.dump({'list': listed, 'packs': packs, 'entrances': entrances, 'items': items}, open(os.path.join(OUT, 'shop.json'), 'w'))
    print(f"{len(listed.get('looks', []))} looks, {len(packs)} emote packs, {len(entrances)} entrances in {OUT}")


if __name__ == '__main__':
    main()
