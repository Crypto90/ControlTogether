// SPDX-License-Identifier: MIT
//
// A QR code of a text, as SVG: for the companion's link in a browser, where no app draws it (ct_qr_svg in the apps).
// After the QR Code generator library of Project Nayuki, Copyright (c) Project Nayuki (MIT License),
// https://www.nayuki.io/page/qr-code-generator-library, which the apps use (third-party/qrcodegen, with the licence's
// full text): bytes only, error correction level Medium.

/** For each version: error correction bytes in a block, and blocks. */
const ECC_BYTES = [0, 10, 16, 26, 18, 24, 16, 18, 22, 22, 26, 30, 22, 22, 24, 24, 28, 28, 26, 26, 26, 26, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28, 28];
const BLOCKS = [0, 1, 1, 1, 2, 2, 4, 4, 4, 5, 5, 5, 8, 9, 9, 10, 10, 11, 13, 14, 16, 17, 17, 18, 20, 21, 23, 25, 26, 28, 29, 31, 33, 35, 37, 38, 40, 43, 45, 47, 49];
const MASKS = [
  (x, y) => (x + y) % 2 === 0, (x, y) => y % 2 === 0, (x) => x % 3 === 0, (x, y) => (x + y) % 3 === 0,
  (x, y) => (Math.floor(x / 3) + Math.floor(y / 2)) % 2 === 0, (x, y) => ((x * y) % 2) + ((x * y) % 3) === 0,
  (x, y) => (((x * y) % 2) + ((x * y) % 3)) % 2 === 0, (x, y) => (((x + y) % 2) + ((x * y) % 3)) % 2 === 0,
];

/** The modules left for data and error correction. */
function rawModules(version) {
  let n = (16 * version + 128) * version + 64;
  if (version >= 2) {
    const align = Math.floor(version / 7) + 2;
    n -= (25 * align - 10) * align - 55;
    if (version >= 7) n -= 36;
  }
  return n;
}

const dataBytes = (version) => Math.floor(rawModules(version) / 8) - ECC_BYTES[version] * BLOCKS[version];

function times(x, y) {
  let z = 0;
  for (let i = 7; i >= 0; i--) {
    z = (z << 1) ^ ((z >>> 7) * 0x11d);
    z ^= ((y >>> i) & 1) * x;
  }
  return z;
}

function divisor(degree) {
  const out = new Array(degree).fill(0);
  out[degree - 1] = 1;
  let root = 1;
  for (let i = 0; i < degree; i++) {
    for (let j = 0; j < degree; j++) out[j] = times(out[j], root) ^ (out[j + 1] || 0);
    root = times(root, 2);
  }
  return out;
}

function remainder(data, by) {
  const out = by.map(() => 0);
  for (const b of data) {
    const factor = b ^ out.shift();
    out.push(0);
    by.forEach((c, i) => { out[i] ^= times(c, factor); });
  }
  return out;
}

/** The text's bytes with their header, padding and error correction, in the order they are drawn. */
function codewords(bytes, version) {
  const bits = [];
  const put = (value, count) => {
    for (let i = count - 1; i >= 0; i--) bits.push((value >>> i) & 1);
  };
  put(4, 4); // bytes
  put(bytes.length, version < 10 ? 8 : 16);
  for (const b of bytes) put(b, 8);
  const room = dataBytes(version) * 8;
  put(0, Math.min(4, room - bits.length));
  put(0, (8 - (bits.length % 8)) % 8);
  for (let pad = 0xec; bits.length < room; pad ^= 0xec ^ 0x11) put(pad, 8);
  const data = [];
  for (let i = 0; i < bits.length; i += 8) data.push(parseInt(bits.slice(i, i + 8).join(''), 2));

  const blocks = BLOCKS[version];
  const ecc = ECC_BYTES[version];
  const raw = Math.floor(rawModules(version) / 8);
  const short = blocks - (raw % blocks);
  const length = Math.floor(raw / blocks);
  const by = divisor(ecc);
  const all = [];
  for (let i = 0, k = 0; i < blocks; i++) {
    const part = data.slice(k, k + length - ecc + (i < short ? 0 : 1));
    k += part.length;
    const end = remainder(part, by);
    if (i < short) part.push(null); // as long as the others
    all.push(part.concat(end));
  }
  const out = [];
  for (let i = 0; i < all[0].length; i++) for (const block of all) if (block[i] !== null) out.push(block[i]);
  return out;
}

/** How hard it is to read: long runs, squares of one colour, what looks like a corner's sign, more dark than light. */
function penalty(at, size) {
  let result = 0;
  const lines = (get) => {
    for (let a = 0; a < size; a++) {
      let colour = false;
      let run = 0;
      const runs = [0, 0, 0, 0, 0, 0, 0];
      const add = (n) => {
        runs.pop();
        runs.unshift(runs[0] === 0 && runs.every((r) => r === 0) ? n + size : n); // a light border before the first
      };
      const signs = () => {
        const n = runs[1];
        const core = n > 0 && runs[2] === n && runs[3] === n * 3 && runs[4] === n && runs[5] === n;
        return (core && runs[0] >= n * 4 && runs[6] >= n ? 1 : 0) + (core && runs[6] >= n * 4 && runs[0] >= n ? 1 : 0);
      };
      for (let b = 0; b < size; b++) {
        if (get(a, b) === colour) {
          run++;
          if (run === 5) result += 3;
          else if (run > 5) result++;
        } else {
          add(run);
          if (!colour) result += signs() * 40;
          colour = !colour;
          run = 1;
        }
      }
      if (colour) {
        add(run);
        run = 0;
      }
      add(run + size); // and one after the last
      result += signs() * 40;
    }
  };
  lines((y, x) => at(x, y));
  lines((x, y) => at(x, y));
  let dark = 0;
  for (let y = 0; y < size; y++) {
    for (let x = 0; x < size; x++) {
      const c = at(x, y);
      if (c) dark++;
      if (x + 1 < size && y + 1 < size && c === at(x + 1, y) && c === at(x, y + 1) && c === at(x + 1, y + 1)) result += 3;
    }
  }
  const total = size * size;
  return result + (Math.ceil(Math.abs(dark * 20 - total * 10) / total) - 1) * 10;
}

/** The code's modules, row by row, true for dark; null for a text too long for any code. */
export function qrModules(text) {
  const bytes = new TextEncoder().encode(text);
  let version = 1;
  while (version <= 40 && dataBytes(version) * 8 < 4 + (version < 10 ? 8 : 16) + bytes.length * 8) version++;
  if (version > 40) return null;
  const size = version * 4 + 17;
  const dark = Array.from({ length: size }, () => new Array(size).fill(false));
  const fixed = Array.from({ length: size }, () => new Array(size).fill(false));
  const set = (x, y, on) => {
    if (x < 0 || y < 0 || x >= size || y >= size) return;
    dark[y][x] = !!on;
    fixed[y][x] = true;
  };

  for (let i = 0; i < size; i++) {
    set(6, i, i % 2 === 0);
    set(i, 6, i % 2 === 0);
  }
  for (const [cx, cy] of [[3, 3], [size - 4, 3], [3, size - 4]]) {
    for (let dy = -4; dy <= 4; dy++) {
      for (let dx = -4; dx <= 4; dx++) {
        const d = Math.max(Math.abs(dx), Math.abs(dy));
        set(cx + dx, cy + dy, d !== 2 && d !== 4);
      }
    }
  }
  const places = [];
  if (version > 1) {
    const count = Math.floor(version / 7) + 2;
    const step = Math.floor((version * 8 + count * 3 + 5) / (count * 4 - 4)) * 2;
    for (let i = 0, at = size - 7; i < count - 1; i++, at -= step) places.unshift(at);
    places.unshift(6);
  }
  const last = places.length - 1;
  places.forEach((x, i) => places.forEach((y, j) => {
    if ((i === 0 && j === 0) || (i === 0 && j === last) || (i === last && j === 0)) return; // the corners' signs
    for (let dy = -2; dy <= 2; dy++) for (let dx = -2; dx <= 2; dx++) set(x + dx, y + dy, Math.max(Math.abs(dx), Math.abs(dy)) !== 1);
  }));
  const format = (mask) => {
    let rem = mask; // level Medium is 0
    for (let i = 0; i < 10; i++) rem = (rem << 1) ^ ((rem >>> 9) * 0x537);
    const bits = ((mask << 10) | rem) ^ 0x5412;
    const bit = (i) => (bits >>> i) & 1;
    for (let i = 0; i <= 5; i++) set(8, i, bit(i));
    set(8, 7, bit(6));
    set(8, 8, bit(7));
    set(7, 8, bit(8));
    for (let i = 9; i < 15; i++) set(14 - i, 8, bit(i));
    for (let i = 0; i < 8; i++) set(size - 1 - i, 8, bit(i));
    for (let i = 8; i < 15; i++) set(8, size - 15 + i, bit(i));
    set(8, size - 8, true);
  };
  format(0);
  if (version >= 7) {
    let rem = version;
    for (let i = 0; i < 12; i++) rem = (rem << 1) ^ ((rem >>> 11) * 0x1f25);
    const bits = (version << 12) | rem;
    for (let i = 0; i < 18; i++) {
      const a = size - 11 + (i % 3);
      const b = Math.floor(i / 3);
      set(a, b, (bits >>> i) & 1);
      set(b, a, (bits >>> i) & 1);
    }
  }

  const words = codewords(bytes, version);
  let i = 0;
  for (let right = size - 1; right >= 1; right -= 2) {
    if (right === 6) right = 5;
    for (let v = 0; v < size; v++) {
      for (let j = 0; j < 2; j++) {
        const x = right - j;
        const y = ((right + 1) & 2) === 0 ? size - 1 - v : v;
        if (fixed[y][x] || i >= words.length * 8) continue;
        dark[y][x] = ((words[i >>> 3] >>> (7 - (i & 7))) & 1) === 1;
        i++;
      }
    }
  }

  let best = 0;
  let least = Infinity;
  MASKS.forEach((mask, n) => {
    format(n);
    const p = penalty((x, y) => dark[y][x] !== (!fixed[y][x] && mask(x, y)), size);
    if (p < least) {
      least = p;
      best = n;
    }
  });
  format(best);
  return dark.map((row, y) => row.map((on, x) => on !== (!fixed[y][x] && MASKS[best](x, y))));
}

/** As ct_qr_svg() draws it, '' for a text too long. */
export function qrSvg(text) {
  const rows = qrModules(text);
  if (!rows) return '';
  const border = 2;
  let path = '';
  rows.forEach((row, y) => row.forEach((on, x) => {
    if (on) path += `M${x + border},${y + border}h1v1h-1z`;
  }));
  const side = rows.length + 2 * border;
  return `<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 ${side} ${side}" shape-rendering="crispEdges"><rect width="100%" height="100%" fill="#f3f1ff"/><path fill="#15122b" d="${path}"/></svg>`;
}
