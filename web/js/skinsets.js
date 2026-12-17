// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Matching skins (docs/controller-skins.md, "Matching skins"): skins that belong together come in
// sets, and a set's item on Ko-fi gives a code for each friend (two or four), every code holding
// the whole set. How the looks server's list names them, read as the desktop's LiveSkins reads it.

const isObject = (v) => v !== null && typeof v === 'object' && !Array.isArray(v);
const obj = (v) => (isObject(v) ? v : {});

/**
 * The sets of matching skins in the looks server's list (docs/controller-skins.md), as LiveSkins
 * reads them: id -> {set, setName, setOf, setKofi, setAbout}. A set's item on Ko-fi gives a code
 * for each friend (two or four), and every code holds the whole set.
 */
export function parseSets(answer) {
  const out = {};
  for (const v of Array.isArray(obj(answer).sets) ? answer.sets : []) {
    const x = obj(v);
    const id = typeof x.id === 'string' ? x.id : '';
    if (!/^[a-z0-9][a-z0-9-]{0,39}$/.test(id) || (x.of !== 2 && x.of !== 4)) continue;
    const kofi = String(x.kofi || '').toLowerCase();
    out[id] = {
      set: id,
      setName: String(typeof x.name === 'string' ? x.name : id).slice(0, 60),
      setOf: x.of,
      setKofi: /^[a-z0-9]{1,40}$/.test(kofi) ? kofi : '',
      setAbout: String(typeof x.about === 'string' ? x.about : '').slice(0, 240),
    };
  }
  return out;
}

/** A skin of the server's list with its set's fields, or none: a set the list does not have is no set. */
export function withSet(skin, sets) {
  const { set, setName, setOf, setKofi, setAbout, ...rest } = obj(skin);
  return Object.assign(rest, typeof set === 'string' && sets[set] ? sets[set] : {});
}
