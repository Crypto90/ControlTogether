// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Writes an MP4 of H.264 and AAC (or Opus) in memory, the index in front, as coplay's Mp4Writer
// (coplay/src/clip.cpp) does: test/web/clip.test.mjs expects the same bytes from both.

/** The NAL units of an Annex B buffer, without their start codes: [begin, length] each. */
export function nalUnits(data) {
  const out = [];
  let begin = -1;
  const close = (end) => {
    while (end > begin && data[end - 1] === 0) end--;
    if (begin >= 0 && end > begin) out.push([begin, end - begin]);
  };
  for (let i = 0; i + 2 < data.length;) {
    if (data[i + 2] > 1) i += 3;
    else if (data[i] === 0 && data[i + 1] === 0 && data[i + 2] === 1) {
      close(i);
      begin = i + 3;
      i += 3;
    } else i++;
  }
  close(data.length);
  return out;
}

/** Bytes that grow, big-endian. */
class Out {
  constructor() {
    this.b = new Uint8Array(1 << 16);
    this.v = new DataView(this.b.buffer);
    this.n = 0;
  }

  room(extra) {
    if (this.n + extra <= this.b.length) return;
    const next = new Uint8Array(Math.max(this.b.length * 2, this.n + extra));
    next.set(this.b.subarray(0, this.n));
    this.b = next;
    this.v = new DataView(next.buffer);
  }

  u8(...values) {
    this.room(values.length);
    for (const x of values) this.b[this.n++] = x;
  }

  u16(...values) {
    this.room(values.length * 2);
    for (const x of values) {
      this.v.setUint16(this.n, x);
      this.n += 2;
    }
  }

  u32(...values) {
    this.room(values.length * 4);
    for (const x of values) {
      this.v.setUint32(this.n, x >>> 0);
      this.n += 4;
    }
  }

  bytes(data) {
    this.room(data.length);
    this.b.set(data, this.n);
    this.n += data.length;
  }

  ascii(s) {
    this.bytes(Uint8Array.from(s, (c) => c.charCodeAt(0)));
  }

  /** A box: its size is filled in when `inside` is done. */
  box(type, inside) {
    const begin = this.n;
    this.u32(0);
    this.ascii(type);
    inside();
    this.v.setUint32(begin, this.n - begin);
  }

  descriptor(tag, size) {
    this.u8(tag, 0x80 | ((size >> 21) & 0x7f), 0x80 | ((size >> 14) & 0x7f), 0x80 | ((size >> 7) & 0x7f), size & 0x7f);
  }
}

const VIDEO_SCALE = 90000;
const MATRIX = [0x10000, 0, 0, 0, 0x10000, 0, 0, 0, 0x40000000];

export class Mp4Writer {
  constructor() {
    this.width = 0;
    this.height = 0;
    this.sps = null;
    this.pps = null;
    this.sound = null;
    this.video = [];
    this.audio = [];
  }

  /** The picture's size and its parameter sets, each without a start code (null: from the first key frame). */
  setVideo(width, height, sps = null, pps = null) {
    this.width = width;
    this.height = height;
    this.sps = sps;
    this.pps = pps;
  }

  /**
   * The sound: 'aac' with its AudioSpecificConfig, or 'opus' (a browser without an AAC encoder); `frame`
   * samples in each of its frames, `priming` of them at the beginning the encoder's run-up.
   */
  setAudio(codec, rate, channels, config, priming, frame = 1024) {
    this.sound = { codec, rate, channels, config, priming, frame };
  }

  /** One picture in Annex B, its times in microseconds from the clip's beginning. */
  addVideo(annexb, ptsUs, dtsUs, key) {
    const units = [];
    let size = 0;
    for (const [begin, length] of nalUnits(annexb)) {
      const type = annexb[begin] & 0x1f;
      if (type === 7 || type === 8) {
        const set = type === 7 ? 'sps' : 'pps';
        // The first picture's own win over what was given before, as in clip.cpp
        if (!this[set] || !this.video.length) this[set] = annexb.slice(begin, begin + length);
        continue;
      }
      if (type === 9 || type === 12) continue;
      units.push([begin, length]);
      size += 4 + length;
    }
    if (!size) return false;
    const data = new Uint8Array(size);
    const v = new DataView(data.buffer);
    let at = 0;
    for (const [begin, length] of units) {
      v.setUint32(at, length);
      data.set(annexb.subarray(begin, begin + length), at + 4);
      at += 4 + length;
    }
    const pts = Math.trunc(ptsUs * VIDEO_SCALE / 1000000);
    let dts = Math.trunc(dtsUs * VIDEO_SCALE / 1000000);
    const last = this.video[this.video.length - 1];
    if (last && dts <= last.dts) dts = last.dts + 1;
    this.video.push({ data, pts, dts, key });
    return true;
  }

  addAudio(data) {
    if (data.length) this.audio.push({ data });
  }

  /** The whole file, or null if there is no picture. `endUs`: when the last picture ends. */
  finish(endUs) {
    const { video, audio } = this;
    if (!video.length || !this.sps || this.sps.length < 4 || !this.pps || !this.pps.length) return null;
    const s = audio.length && this.sound ? this.sound : null;
    // Pictures an encoder reordered are decoded that much earlier, as in clip.cpp
    const late = video.reduce((most, x) => Math.max(most, x.dts - x.pts), 0);
    for (const x of video) x.dts -= late;
    const first = video[0].dts;
    const end = Math.max(Math.trunc(endUs * VIDEO_SCALE / 1000000), video[video.length - 1].dts + 1);
    const movieMs = Math.trunc((end - first - late) * 1000 / VIDEO_SCALE);

    // Half a second of pictures, then of sound, in turn
    const order = [];
    let offset = 0;
    const frame = s ? Math.trunc(s.frame * VIDEO_SCALE / s.rate) : 0;
    for (let v = 0, a = 0, until = VIDEO_SCALE / 2; v < video.length || (s && a < audio.length); until += VIDEO_SCALE / 2) {
      const cv = { track: 0, first: v, count: 0, offset };
      for (; v < video.length && video[v].dts - first < until; v++, cv.count++) offset += video[v].data.length;
      if (cv.count) order.push(cv);
      const ca = { track: 1, first: a, count: 0, offset };
      for (; s && a < audio.length && (a * frame < until || v >= video.length); a++, ca.count++) offset += audio[a].data.length;
      if (ca.count) order.push(ca);
    }

    const file = new Out();
    file.box('ftyp', () => {
      file.ascii('isom');
      file.u32(0x200);
      file.ascii('isomiso2avc1mp41');
    });
    const head = file.n;
    // Twice: the first time to know how long the index is, which says where the samples begin
    for (let round = 0, begin = 0; round < 2; round++) {
      file.n = head;
      file.box('moov', () => this.index(file, s, order, begin, first, end, movieMs));
      begin = file.n + 8;
    }
    file.box('mdat', () => {
      for (const c of order) {
        const samples = c.track ? audio : video;
        for (let i = c.first; i < c.first + c.count; i++) file.bytes(samples[i].data);
      }
    });
    return file.b.slice(0, file.n);
  }

  index(m, s, order, dataBegin, first, end, movieMs) {
    m.box('mvhd', () => {
      m.u32(0, 0, 0, 1000, movieMs, 0x10000);
      m.u16(0x100, 0);
      m.u32(0, 0, ...MATRIX, 0, 0, 0, 0, 0, 0, s ? 3 : 2);
    });
    for (let t = 0; t < (s ? 2 : 1); t++) {
      const isVideo = t === 0;
      const samples = isVideo ? this.video : this.audio;
      const chunks = order.filter((c) => c.track === t);
      m.box('trak', () => {
        m.box('tkhd', () => {
          m.u32(3, 0, 0, t + 1, 0, movieMs, 0, 0);
          m.u16(0, isVideo ? 0 : 1, isVideo ? 0 : 0x100, 0);
          m.u32(...MATRIX, isVideo ? this.width << 16 : 0, isVideo ? this.height << 16 : 0);
        });
        m.box('edts', () => m.box('elst', () => m.u32(0, 1, movieMs, isVideo ? Math.max(0, this.video[0].pts - first) : s.priming, 0x10000)));
        m.box('mdia', () => {
          m.box('mdhd', () => {
            m.u32(0, 0, 0, isVideo ? VIDEO_SCALE : s.rate, isVideo ? end - first : this.audio.length * s.frame);
            m.u16(0x55c4, 0);
          });
          m.box('hdlr', () => {
            m.u32(0, 0);
            m.ascii(isVideo ? 'vide' : 'soun');
            m.u32(0, 0, 0);
            m.ascii('ControlTogether\0');
          });
          m.box('minf', () => {
            if (isVideo) m.box('vmhd', () => m.u32(1, 0, 0));
            else m.box('smhd', () => m.u32(0, 0));
            m.box('dinf', () => m.box('dref', () => {
              m.u32(0, 1);
              m.box('url ', () => m.u32(1));
            }));
            m.box('stbl', () => {
              m.box('stsd', () => {
                m.u32(0, 1);
                if (isVideo) this.avc1(m);
                else if (s.codec === 'opus') this.opus(m, s);
                else this.mp4a(m, s);
              });
              const runs = (type, value) => {
                const list = [];
                for (let i = 0; i < samples.length; i++) {
                  const v = value(i);
                  if (list.length && list[list.length - 1][1] === v) list[list.length - 1][0]++;
                  else list.push([1, v]);
                }
                m.box(type, () => {
                  m.u32(0, list.length);
                  for (const [n, v] of list) m.u32(n, v);
                });
              };
              runs('stts', (i) => (isVideo ? (i + 1 < samples.length ? samples[i + 1].dts : end) - samples[i].dts : s.frame));
              if (isVideo) {
                if (samples.some((x) => x.pts !== x.dts)) runs('ctts', (i) => samples[i].pts - samples[i].dts);
                m.box('stss', () => {
                  m.u32(0, samples.filter((x) => x.key).length);
                  samples.forEach((x, i) => x.key && m.u32(i + 1));
                });
              }
              m.box('stsc', () => {
                const list = [];
                chunks.forEach((c, i) => {
                  if (!list.length || list[list.length - 1][1] !== c.count) list.push([i + 1, c.count]);
                });
                m.u32(0, list.length);
                for (const [n, count] of list) m.u32(n, count, 1);
              });
              m.box('stsz', () => {
                m.u32(0, 0, samples.length);
                for (const x of samples) m.u32(x.data.length);
              });
              m.box('stco', () => {
                m.u32(0, chunks.length);
                for (const c of chunks) m.u32(dataBegin + c.offset);
              });
            });
          });
        });
      });
    }
  }

  avc1(m) {
    m.box('avc1', () => {
      m.u32(0);
      m.u16(0, 1);
      m.u32(0, 0, 0, 0);
      m.u16(this.width, this.height);
      m.u32(0x480000, 0x480000, 0);
      m.u16(1);
      m.u32(0, 0, 0, 0, 0, 0, 0, 0);
      m.u16(24, 0xffff);
      m.box('avcC', () => {
        m.u8(1, this.sps[1], this.sps[2], this.sps[3], 0xff, 0xe1);
        m.u16(this.sps.length);
        m.bytes(this.sps);
        m.u8(1);
        m.u16(this.pps.length);
        m.bytes(this.pps);
      });
      m.box('colr', () => {
        m.ascii('nclx');
        m.u16(1, 1, 1);
        m.u8(0);
      });
    });
  }

  entry(m, type, s, inside) {
    m.box(type, () => {
      m.u32(0);
      m.u16(0, 1);
      m.u32(0, 0);
      m.u16(s.channels, 16);
      m.u32(0, s.rate * 65536);
      inside();
    });
  }

  mp4a(m, s) {
    this.entry(m, 'mp4a', s, () => m.box('esds', () => {
      m.u32(0);
      const config = s.config.length + 5;
      m.descriptor(3, 3 + 5 + 13 + config + 5 + 1);
      m.u16(0);
      m.u8(0);
      m.descriptor(4, 13 + config);
      m.u8(0x40, 0x15, 0);
      m.u16(0);
      m.u32(0, 0);
      m.descriptor(5, s.config.length);
      m.bytes(s.config);
      m.descriptor(6, 1);
      m.u8(2);
    }));
  }

  opus(m, s) {
    this.entry(m, 'Opus', s, () => m.box('dOps', () => {
      m.u8(0, s.channels);
      m.u16(s.priming);
      m.u32(s.rate);
      m.u16(0);
      m.u8(0);
    }));
  }
}
