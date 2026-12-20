// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The people's controller skins and nameplates, where clip.mjs was given a folder with the looks server's signed
// files of released looks (--pieces); without it everybody has a free colour and a plain name. Never put such a
// file, or a picture with one, into the repository.

import { addPlates } from '/web/js/nameplates.js';
import { addPlateArt, readPlateArtFile, setPlateArtSource } from '/web/js/platesart.js';

const here = new URLSearchParams(location.search).has('pieces');

export async function bringPieces() {
  if (!here) return;
  addPlates((await (await fetch('/pieces/plates.json')).json()).plates);
  setPlateArtSource(async (id, part) => {
    const r = await fetch(`/pieces/plates/${id}${part === 'large' ? '.large' : ''}.psrptplate`);
    const read = r.ok ? await readPlateArtFile(new Uint8Array(await r.arrayBuffer())) : {};
    if (read.art) addPlateArt(read.art);
    else console.error(`no nameplate ${id}: ${read.error || r.status}`);
  });
}

export async function styleOf(p) {
  const plain = { shape: p.pad.shape, colour: p.pad.colour, own: p.pad.own || '', plate: '' };
  if (!here) return { style: plain, skin: null };
  const r = await fetch(`/pieces/skins/${p.skin}.psrptskin`);
  return { style: { ...plain, plate: p.plate }, skin: r.ok ? new Uint8Array(await r.arrayBuffer()) : null };
}
