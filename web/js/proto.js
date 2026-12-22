// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The co-play protocol as a guest in a web browser speaks it: the packets of
// coplay/include/coplay/protocol.h without header and seal (see web.h there).
// Every message on the data channel is one byte of type and the payload.

import { Reader, Writer } from './bytes.js';

export const PROTOCOL_VERSION = 5;

export const PT = {
  Hello: 0x01,
  /** The host heard the Hello and lets this player in by hand: keep asking, and wait. */
  Waiting: 0x06,
  Welcome: 0x02,
  Reject: 0x03,
  Input: 0x10,
  Ping: 0x11,
  Pong: 0x12,
  VoiceUp: 0x13,
  CamUp: 0x14,
  ChatUp: 0x15,
  ChatAck: 0x16,
  KeyMouse: 0x17,
  WakeUp: 0x18,
  /** guest -> host: the chat is read up to a message (u32 seq, the host's numbering). */
  ChatSeen: 0x19,
  /** guest -> host: a reaction given or taken back; sent again until a ChatMark shows it. */
  ChatReactUp: 0x1a,
  /** guest -> host: a ChatMark has arrived (u32 its mark number). */
  ChatMarkAck: 0x1b,
  /** guest -> host: delete an own message for everybody (u32 seq); sent again until a ChatMark shows it. */
  ChatDeleteUp: 0x1c,
  /** guest -> host: the player in control hands it on (controlUpFrame); sent a few times, acted on once. */
  ControlUp: 0x1d,
  /** Which picture this guest wants (pictureUpFrame). Hosts before 0.8.0 ignore it. */
  PictureUp: 0x1e,
  /** guest -> host: switch the host's game computer to Game Mode (1) or Desktop Mode (2), where the host lets guests (from 0.9.7). */
  ModeSwitchUp: 0x1f,
  Video: 0x20,
  Audio: 0x21,
  Haptics: 0x22,
  State: 0x23,
  VideoConfig: 0x24,
  Inputs: 0x25,
  Voice: 0x26,
  Cam: 0x27,
  Chat: 0x28,
  ChatUpAck: 0x29,
  /** host -> guest, answered with ChatMarkAck: how far somebody has read, or a reaction. */
  ChatMark: 0x2a,
  /** Which picture this guest gets, and why (readPicture). Only from hosts that offer a choice. */
  Picture: 0x2b,
  /**
   * The room's music, a program on the host's computer it shares (MEDIA_MUSIC): u32 sequence, then
   * one Opus frame, stereo, 48 kHz, 20 ms. Only to guests that ask for it (WANT_MUSIC).
   */
  Music: 0x2d,
  /** What the room's music is now (readMusicNow): to everybody, every two seconds and at each change. From 0.9.8. */
  MusicNow: 0x2e,
  /**
   * The host asks whether this guest is one of its friends (it lets its friends control its computer):
   * friends/crypto.js answerFriendAsk(). From 1.0.0.
   */
  FriendAsk: 0x2f,
  Nack: 0x30,
  KeyframeRequest: 0x31,
  /** A press of the room's music's controls (musicControlFrame), where the host lets guests. From 0.9.8. */
  MusicControlUp: 0x32,
  /** A guest's own music to the room (musicUpFrame), where the host lets guests. From 0.9.8. */
  MusicUp: 0x33,
  /** What a guest's own music is (musicNowUpFrame); kind 0 when it stops. From 0.9.8. */
  MusicNowUp: 0x34,
  /** A friend's answer to FriendAsk, sealed so that only the host reads who it is. Older hosts ignore it. From 1.0.0. */
  FriendProof: 0x35,
  /** How the picture arrives and plays here (statsFrame), once a second, for the host's statistics. From 1.0.1. */
  StatsUp: 0x36,
  /** An emote of ours (emoteUpFrame), sent twice; the host passes one a second of each player on. Older hosts ignore it. From 1.3.0. */
  EmoteUp: 0x37,
  /** host -> guest: somebody's emote, the host's own too (readEmote), sent twice: each (slot, id) once. From 1.3.0. */
  Emote: 0x38,
  /** This player saved a clip of the last seconds (clipUpFrame), sent twice. Nothing of it goes anywhere. Older hosts ignore it. From 1.4.0. */
  ClipUp: 0x39,
  /** host -> guest: somebody saved a clip, the host too (readClipNews), sent twice: each (slot, id) once. From 1.4.0. */
  Clip: 0x3a,
  /**
   * host -> guest: the host made a new invite, and this is its key (readNewKey), for whoever is in: with it
   * they get back in. Sent again until NewKeyAck (u32, its number) says it is here. From 1.4.6.
   */
  NewKey: 0x3d,
  NewKeyAck: 0x3e,
  Bye: 0x40,
  BlobRequest: 0x41,
  BlobChunk: 0x42,
};

export const REJECT_FULL = 1;
export const REJECT_VERSION = 2;
/** The host did not let this player in, or removed and blocked it. */
export const REJECT_REFUSED = 3;
/** The host has closed the session to newcomers. */
export const REJECT_LOCKED = 4;

export const BYE_QUIT = 0;
export const BYE_KICKED = 1;
export const BYE_HOST_ENDED = 2;
export const BYE_RECONNECTING = 3;
/** A guest left and asks the host to put the console to sleep; only where PARTICIPANT_MAY_SLEEP says it may. */
export const BYE_SLEEP = 4;
/** From 1.4.1: a guest from a streamer's viewer queue whose turn is over (docs/viewer-queue.md). */
export const BYE_TURN_OVER = 5;

/** What the host does not let this guest do (coplay protocol.h GuestRights, SessionState::rights). */
export const RIGHT_NO_CAMERA = 1 << 0;
export const RIGHT_NO_CHAT = 1 << 1;
export const RIGHT_FROM_QUEUE = 1 << 2;
/** The longest ticket of a viewer queue (coplay kMaxTicketLength). */
export const MAX_TICKET = 64;

export const WANT_VIDEO = 1 << 0;
export const WANT_AUDIO = 1 << 1;
export const WANT_HAPTICS = 1 << 2;
export const WANT_INPUTS = 1 << 3;
export const WANT_VOICE = 1 << 4;
export const WANT_CAMS = 1 << 5;
/** The room's music (PT.Music). A host that does not know it leaves it out, so asking is always safe. */
export const WANT_MUSIC = 1 << 6;

export const MEDIA_VOICE = 1 << 0;
export const MEDIA_MUTED = 1 << 1;
export const MEDIA_CAMERA = 1 << 2;
export const MEDIA_SILENCED = 1 << 3;
/** Streams the session live (Twitch, say) right now; shown next to the name. */
export const MEDIA_LIVE = 1 << 4;
/** Asks to be left out of everybody else's live streams (voice, webcam, name). */
export const MEDIA_NO_STREAMS = 1 << 5;
/** The host's own (slot 0): it shares music with the room right now (PT.Music). */
export const MEDIA_MUSIC = 1 << 6;
/** The host's own: its music may go into the players' live streams too. The page does not stream, so it only knows the bit. */
export const MEDIA_MUSIC_IN_STREAMS = 1 << 7;

/** Whether the host shares music with the room in this session state: its own entry, slot 0, says so. */
export function hostSharesMusic(state) {
  const host = state && state.participants ? state.participants.find((p) => p.slot === 0) : null;
  return !!host && (host.media & MEDIA_MUSIC) !== 0;
}

export const PARTICIPANT_HOST = 1 << 0;
export const PARTICIPANT_CAN_CONTROL = 1 << 1;
export const PARTICIPANT_IN_CONTROL = 1 << 2;
/** May put the console to sleep when leaving. The host always may; guests if the host has allowed it. */
export const PARTICIPANT_MAY_SLEEP = 1 << 3;
/** The host lets this player use mouse and keyboard in the game on its computer. */
export const PARTICIPANT_KEY_MOUSE = 1 << 4;
/** The room stays while the console sleeps, and this player may wake it. */
export const PARTICIPANT_MAY_WAKE = 1 << 5;
/** Joined from a web browser, without the app. A host older than 0.5.3 does not say it. */
export const PARTICIPANT_WEB = 1 << 6;
/** Supports the project: the host checked the player's supporter key. A heart. */
export const PARTICIPANT_SUPPORTER = 1 << 7;

/** Asks the host to switch its game computer to Game Mode (1) or Desktop Mode (2). */
export function modeSwitchFrame(mode) {
  const w = new Writer(2);
  w.u8(PT.ModeSwitchUp);
  w.u8(mode);
  return w.done();
}

/**
 * A game computer's modes in the stream info's last three flag bits (from 0.9.7, as
 * coplay/src/protocol.cpp GcModeBits): which way it switches (1 to the desktop, 2 to Game Mode,
 * 3 its desktop asks on its own screen what to share), and where the host lets guests switch it,
 * the mode it is in (1 Game Mode, 2 Desktop Mode). From 1.0.0, 7: the host's app comes back to
 * its game computer after a drop (gcSwitching 5, GC_RECONNECTING).
 */
const GC_SWITCHING = [0, 1, 2, 3, 0, 0, 3, 5];
/** gcSwitching while the host's app comes back to its game computer after a drop (kGcSwitchingReconnecting). */
export const GC_RECONNECTING = 5;
const GC_MODE = [0, 0, 0, 0, 1, 2, 2, 0];

/** The stream info's flags byte → {gcSwitching, gcMode}. */
export function gcModesOf(flags) {
  const bits = (flags >> 5) & 7;
  return { gcSwitching: GC_SWITCHING[bits], gcMode: GC_MODE[bits] };
}

/** What MusicNow says plays: nothing, a program's sound on the host's computer, the host's own files. */
export const MUSIC_NONE = 0;
export const MUSIC_PROGRAM = 1;
export const MUSIC_FILES = 2;
/** What a guest presses (musicControlFrame). */
export const MUSIC_PLAY = 1;
export const MUSIC_PAUSE = 2;
export const MUSIC_NEXT = 3;
export const MUSIC_PREVIOUS = 4;
export const MUSIC_SEEK = 5;

/**
 * What the room's music is now (coplay::MusicNow): {kind, playing, track, positionMs, durationMs,
 * title, artist, album, cover (a blob reference), index, count, guestsControl, guestsPlay, dj}, or null.
 */
export function readMusicNow(payload) {
  const r = new Reader(payload);
  const m = {
    kind: r.u8(),
    playing: (r.u8() & 1) !== 0,
    track: r.u32(),
    positionMs: r.u32(),
    durationMs: r.u32(),
    title: r.str8(),
    artist: r.str8(),
    album: r.str8(),
    cover: readBlobRef(r),
    index: r.u16(),
    count: r.u16(),
  };
  if (!r.ok) return null;
  const flags = r.remaining > 0 ? r.u8() : 0;
  m.guestsControl = (flags & 1) !== 0;
  m.guestsPlay = (flags & 2) !== 0;
  // Whose music it is: a guest's slot, 0 the host's
  m.dj = r.remaining > 0 ? r.u8() : 0;
  // The host's list (a blob) and its Spotify Jam
  m.list = r.remaining >= 10 ? readBlobRef(r) : { hash: new Uint8Array(8), size: 0, valid: false };
  m.jam = r.remaining > 0 ? r.str8() : '';
  if (!r.ok) return null;
  // A kind of a newer host: as nothing
  if (m.kind > MUSIC_FILES) m.kind = MUSIC_NONE;
  return m;
}

/** A song of the host's list now, or after the one that plays (musicControlFrame's action). */
export const MUSIC_PLAY_INDEX = 6;
export const MUSIC_PLAY_NEXT = 7;

/** The host's list (coplay WriteMusicList): {total, entries: [{title, artist, durationMs}]}, or null. */
export function readMusicList(bytes) {
  const r = new Reader(bytes);
  const total = r.u16();
  const n = r.u16();
  const entries = [];
  for (let i = 0; i < n && r.ok; i++) entries.push({ title: r.str8(), artist: r.str8(), durationMs: r.u32() });
  return r.ok ? { total, entries } : null;
}

/** The name a choice from a list gives it: its first four hash bytes. */
export function musicListId(ref) {
  return ((ref.hash[0] << 24) | (ref.hash[1] << 16) | (ref.hash[2] << 8) | ref.hash[3]) >>> 0;
}

/** A press of the room's music's controls: u32 seq, u8 action, u32 track, u32 position. */
export function musicControlFrame(seq, action, track, positionMs = 0) {
  const w = new Writer(14);
  w.u8(PT.MusicControlUp);
  w.u32(seq >>> 0);
  w.u8(action);
  w.u32(track >>> 0);
  w.u32(Math.max(0, Math.round(positionMs)) >>> 0);
  return w.done();
}

/** One Opus frame of our own music to the room: u32 sequence, then the frame. */
export function musicUpFrame(seq, opus) {
  const w = new Writer(5 + opus.length);
  w.u8(PT.MusicUp);
  w.u32(seq >>> 0);
  w.bytes(opus);
  return w.done();
}

/** What our own music is (coplay::MusicNow as WriteMusicNow writes it); kind 0 when it stops. */
export function musicNowUpFrame(m) {
  const enc = new TextEncoder();
  const text = (t) => {
    // At most 120 bytes, cut where a character ends
    let b = enc.encode(String(t || ''));
    if (b.length > 120) {
      let n = 120;
      while (n > 0 && (b[n] & 0xc0) === 0x80) n--;
      b = b.subarray(0, n);
    }
    return b;
  };
  const title = text(m.title), artist = text(m.artist), album = text(m.album);
  const w = new Writer(40 + title.length + artist.length + album.length);
  w.u8(PT.MusicNowUp);
  w.u8(m.kind || 0);
  w.u8(m.playing ? 1 : 0);
  w.u32((m.track || 0) >>> 0);
  w.u32(Math.max(0, Math.round(m.positionMs || 0)) >>> 0);
  w.u32(Math.max(0, Math.round(m.durationMs || 0)) >>> 0);
  w.u8(title.length);
  w.bytes(title);
  w.u8(artist.length);
  w.bytes(artist);
  w.u8(album.length);
  w.bytes(album);
  writeBlobRef(w, null);
  w.u16(m.index || 0);
  w.u16(m.count || 0);
  w.u8(0);
  w.u8(0);
  return w.done();
}

/** Asks the host to wake its sleeping console. */
export function wakeFrame() {
  const w = new Writer(1);
  w.u8(PT.WakeUp);
  return w.done();
}

export const BATTERY_UNKNOWN = 0xff;
export const BATTERY_WIRED = 0xfe;

export const CONTROLLER_NONE = 0;
export const CONTROLLER_DUALSENSE = 1;
export const CONTROLLER_XBOX = 2;
export const CONTROLLER_OTHER = 3;
export const CONTROLLER_DUALSHOCK4 = 4;

// ------------------------------------------------------------------ pictures
//
// The console's picture as it is (the original), or a smaller one the host makes (H.264, at most
// 720 lines). Each numbers its frames in a range of its own (the top two bits of the frame's
// number) and its parameter sets too (the top bit of the VideoConfig id): protocol.h, PictureStep.

export const STEP_ORIGINAL = 0;
export const STEP_SMALLER = 1;
export const CONFIG_STEP_BIT = 0x8000;

/** Which picture a frame belongs to, by its number. */
export function frameStep(frameSeq) {
  return frameSeq >>> 30 === 1 ? STEP_SMALLER : STEP_ORIGINAL;
}

/** Which picture parameter sets belong to, by their VideoConfig id. */
export function configStep(id) {
  return id & CONFIG_STEP_BIT ? STEP_SMALLER : STEP_ORIGINAL;
}

/** What a guest asks for: the host decides, the original, the smaller one. */
export const PICTURE_AUTO = 0;
export const PICTURE_ORIGINAL = 1;
export const PICTURE_SMALLER = 2;
/** This browser cannot decode the original picture (H.265): Auto gives it the smaller one. */
export const PICTURE_CANNOT_DECODE_ORIGINAL = 1 << 0;
/** The host offers the smaller picture (its setting). */
export const PICTURE_OFFERED = 1 << 0;
/** Why a guest gets its picture, by PictureReason. */
export const PICTURE_REASONS = ['chosen', 'smooth', 'behind', 'loss', 'cannotDecode', 'notOffered', 'unavailable', 'trying'];
const PICTURE_CHOICES = ['auto', 'original', 'smaller'];

export function pictureUpFrame(choice, flags = 0) {
  return new Uint8Array([PT.PictureUp, choice, flags]);
}

function readPictureFormat(r) {
  const f = {};
  f.codec = r.u8();
  f.width = r.u16();
  f.height = r.u16();
  f.fps = r.u8();
  f.kbps = r.u32();
  return f;
}

/**
 * @returns {{choice: string, step: string, target: string, reason: string, offered: boolean, retryMs: number,
 *   original: object, smaller: object}|null}
 */
export function readPicture(payload) {
  const r = new Reader(payload);
  const choice = r.u8();
  const step = r.u8();
  const target = r.u8();
  const reason = r.u8();
  const flags = r.u8();
  const retryMs = r.u32();
  const original = readPictureFormat(r);
  const smaller = readPictureFormat(r);
  if (!r.ok || choice > 2 || step > 1 || target > 1 || original.codec > CODEC_H265_HDR || smaller.codec > CODEC_H265_HDR) return null;
  return {
    choice: PICTURE_CHOICES[choice],
    step: step === STEP_SMALLER ? 'smaller' : 'original',
    target: target === STEP_SMALLER ? 'smaller' : 'original',
    // A reason of a later version reads as the one that says least
    reason: PICTURE_REASONS[reason] || 'chosen',
    offered: (flags & PICTURE_OFFERED) !== 0,
    retryMs,
    original,
    smaller,
  };
}

export const CODEC_H264 = 0;
export const CODEC_H265 = 1;
export const CODEC_H265_HDR = 2;

export const MIX_TOGETHER = 0;
export const MIX_LAST_ACTIVE = 1;
export const MIX_HOST_ONLY = 2;
/** Every player on a controller of their own: a game on the host's computer. */
export const MIX_EACH_OWN = 3;

/** Where the game runs (StreamInfo source). */
export const SOURCE_CONSOLE = 0;
export const SOURCE_COMPUTER = 1;
export const SOURCE_XBOX_APP = 2;

export const MAX_PAYLOAD = 1232 - 14 - 16;
export const VIDEO_FRAGMENT_SIZE = 1160;
export const MAX_VIDEO_FRAME_SIZE = 2 * 1024 * 1024;
export const MAX_NAME = 32;
/** Guests in a room at most (the app's kMaxGuests); the page says it reads that many (ABILITY_BIG_ROOMS). */
export const MAX_GUESTS = 16;
/** What the page can do, said at the end of its Hello (the app's HelloAbilities). */
export const ABILITY_BIG_ROOMS = 1;
/** Sends how the picture arrives and plays here (StatsUp), once a second (from 1.0.1). */
export const ABILITY_STATS = 4;
/** A number of a stats report that is not known (the app's kStatUnknown16, kStatUnknown32). */
export const STAT_UNKNOWN16 = 0xffff;
export const STAT_UNKNOWN32 = 0xffffffff;
/** Frame times in one report at most, each in halves of a millisecond (the app's kMaxReportFrameTimes, kFrameTimeUnitUs). */
export const MAX_REPORT_FRAME_TIMES = 240;
export const MAX_VOICE_FRAME = 1000;
export const CAM_FRAGMENT_SIZE = 1150;
export const MAX_CAM_FRAME = 256 * 1024;
export const BLOB_CHUNK_SIZE = 1024;
export const MAX_AVATAR_SIZE = 48 * 1024;
export const MAX_CHAT_TEXT = 400;

export const VIDEO_KEY = 1 << 0;
export const VIDEO_RECOVERED = 1 << 1;
export const VIDEO_RETRANSMIT = 1 << 2;

export const NACK_WHOLE_FRAME = 0xffff;
export const CHAT_HISTORY = 1 << 0;

/* Same bit values as the app's controller buttons. */
export const BTN = {
  Cross: 1 << 0,
  Circle: 1 << 1,
  Square: 1 << 2,
  Triangle: 1 << 3,
  DpadLeft: 1 << 4,
  DpadRight: 1 << 5,
  DpadUp: 1 << 6,
  DpadDown: 1 << 7,
  L1: 1 << 8,
  R1: 1 << 9,
  L3: 1 << 10,
  R3: 1 << 11,
  Options: 1 << 12,
  Share: 1 << 13,
  Touchpad: 1 << 14,
  Ps: 1 << 15,
};

/** A message: the type and its payload. */
export function frame(type, payload) {
  const out = new Uint8Array(1 + (payload ? payload.length : 0));
  out[0] = type;
  if (payload) out.set(payload, 1);
  return out;
}

/** A picture's (or a skin's) reference: the first 8 bytes of its SHA-256, and its size. */
const BLOB_HASH_SIZE = 8;

function readBlobRef(r) {
  const hash = r.bytes(BLOB_HASH_SIZE).slice();
  const size = r.u16();
  return { hash, size, valid: size !== 0 };
}

function writeBlobRef(w, ref) {
  w.bytes(ref && ref.size ? ref.hash : new Uint8Array(8));
  w.u16(ref && ref.size ? ref.size : 0);
}

function readStreamInfo(r) {
  const codec = r.u8();
  const width = r.u16();
  const height = r.u16();
  const fps = r.u8();
  const flags = r.u8();
  return {
    codec, width, height, fps, ps5: (flags & 1) !== 0, dualsense: (flags & 2) !== 0, source: (flags >> 2) & 3,
    // The console sleeps and the room stays
    asleep: (flags & 0x10) !== 0,
    // A game computer switches between Game Mode and Desktop Mode; and whether guests may switch it
    ...gcModesOf(flags),
  };
}

function readAudioHeader(r) {
  return {
    valid: r.u8() !== 0,
    channels: r.u8(),
    bits: r.u8(),
    rate: r.u32(),
    frameSize: r.u32(),
    unknown: r.u32(),
  };
}

function readFeedback(r) {
  const f = {};
  f.rumbleSeq = r.u16();
  f.rumbleLeft = r.u8();
  f.rumbleRight = r.u8();
  f.triggerSeq = r.u16();
  f.triggerTypeLeft = r.u8();
  f.triggerTypeRight = r.u8();
  f.triggerLeft = r.bytes(10).slice();
  f.triggerRight = r.bytes(10).slice();
  f.ledSeq = r.u16();
  f.led = r.bytes(3).slice();
  f.playerIndexSeq = r.u16();
  f.playerIndex = r.u8();
  f.hapticIntensitySeq = r.u16();
  f.hapticIntensity = r.u8();
  f.triggerIntensitySeq = r.u16();
  f.triggerIntensity = r.u8();
  f.motionResetSeq = r.u16();
  return f;
}

// ------------------------------------------------------------------ how a player's controller looks
//
// coplay/include/coplay/protocol.h (LookKind, PlayerLook): a free colour by its name, or a skin of the
// project's (web/js/skinrender.js) that travels like a picture. Each look on the wire is its kind,
// its length and its bytes, so that a kind this page does not know is skipped.

export const LOOK_NONE = 0;
export const LOOK_COLOUR = 1;
export const LOOK_SKIN = 2;
/**
 * From 0.9.8: a free colour for each controller ({colour, colourDs4, colourXb}; "" for the nearest
 * of the PS5 one). Sent only when one of the PS4's or the Xbox's own is chosen: otherwise as
 * LOOK_COLOUR, which every version reads (coplay's LookKind::Colours).
 */
export const LOOK_COLOURS = 3;
export const MAX_LOOK_COLOUR = 32;

/** A free colour's name as a look may carry it: printable ASCII, at most 32; '' otherwise. */
export function cleanLookColour(name) {
  const s = String(name ?? '');
  return s.length > 0 && s.length <= MAX_LOOK_COLOUR && /^[\x20-\x7e]+$/.test(s) ? s : '';
}

/** @param {{kind: number, colour?: string, colourDs4?: string, colourXb?: string, skin?: object}} look */
export function writeLook(w, look) {
  if (look && (look.kind === LOOK_COLOUR || look.kind === LOOK_COLOURS) && cleanLookColour(look.colour)) {
    const name = cleanLookColour(look.colour);
    const ds4 = look.kind === LOOK_COLOURS ? cleanLookColour(look.colourDs4) : '';
    const xb = look.kind === LOOK_COLOURS ? cleanLookColour(look.colourXb) : '';
    // Nothing of the PS4's or the Xbox's own: as every version reads it
    if (!ds4 && !xb) {
      w.u8(LOOK_COLOUR);
      w.str8(name, MAX_LOOK_COLOUR);
      return;
    }
    w.u8(LOOK_COLOURS);
    w.u8(3 + name.length + ds4.length + xb.length);
    w.str8(name, MAX_LOOK_COLOUR);
    w.str8(ds4, MAX_LOOK_COLOUR);
    w.str8(xb, MAX_LOOK_COLOUR);
    return;
  }
  if (look && look.kind === LOOK_SKIN && look.skin && look.skin.valid) {
    w.u8(LOOK_SKIN);
    w.u8(BLOB_HASH_SIZE + 2);
    writeBlobRef(w, look.skin);
    return;
  }
  w.u8(LOOK_NONE);
  w.u8(0);
}

/** One look; null if it is cut short. A kind of a later version reads as none. */
export function readLook(r) {
  const kind = r.u8();
  const len = r.u8();
  if (!r.ok || r.remaining < len) return null;
  const bytes = r.bytes(len);
  if (kind === LOOK_COLOUR) {
    const colour = cleanLookColour(String.fromCharCode(...bytes));
    return colour ? { kind: LOOK_COLOUR, colour } : { kind: LOOK_NONE };
  }
  if (kind === LOOK_COLOURS) {
    const inner = new Reader(bytes);
    const name = (n) => String.fromCharCode(...inner.bytes(n));
    const colour = cleanLookColour(name(inner.u8()));
    const colourDs4 = inner.ok ? cleanLookColour(name(inner.u8())) : '';
    const colourXb = inner.ok ? cleanLookColour(name(inner.u8())) : '';
    if (!inner.ok || !colour) return { kind: LOOK_NONE };
    return colourDs4 || colourXb ? { kind: LOOK_COLOURS, colour, colourDs4, colourXb } : { kind: LOOK_COLOUR, colour };
  }
  if (kind === LOOK_SKIN && len === BLOB_HASH_SIZE + 2) {
    const skin = readBlobRef(new Reader(bytes));
    return skin && skin.valid ? { kind: LOOK_SKIN, skin } : { kind: LOOK_NONE };
  }
  return { kind: LOOK_NONE };
}

/**
 * The first message: the version in front, then what a guest says about itself. `supporterProof` and
 * `supporterSig` (64 bytes): the looks server's proof that we support the project and its signature for
 * this Hello (supporterproof.js), for the heart next to our name; never the supporter key itself.
 * `wears`: what we wear that everybody sees ("entrance:<id>", coplay protocol.h Wear): the page has no
 * ownership proofs, so only a supporter's, which their proof covers, and never one that is not sold
 * (Kindred); written after the supporter's proof, without a proof of their own.
 * `ticket`: the one-time ticket a streamer's viewer queue gave us (docs/viewer-queue.md), after the wears.
 */
export function helloFrame({ nonce, want, controller, name, avatar, media, battery, playerId, look, supporterProof, supporterSig, wears, ticket }) {
  const w = new Writer(96);
  w.u8(PT.Hello);
  w.u8(PROTOCOL_VERSION);
  w.bytes(nonce);
  w.u8(want);
  w.u8(controller);
  w.str8(name, MAX_NAME);
  writeBlobRef(w, avatar);
  w.u8(media);
  w.u8(battery);
  w.bytes(playerId); // 8 random bytes, the same for as long as the page is open
  w.u8(ABILITY_BIG_ROOMS | ABILITY_STATS); // reads rooms of up to MAX_GUESTS guests, says how the picture plays
  // Then, as the app writes them, each part when a later one follows: the supporter key's place (apps
  // before 1.2.3 sent the key; it opens the project's relay, room links and looks, so it stays empty),
  // how our controller looks, a skin's proof (the page wears none), and the supporter's proof
  const looks = !!(look && look.kind !== LOOK_NONE);
  const proof = typeof supporterProof === 'string' && supporterProof.length > 0 && supporterProof.length <= 1024
    && supporterSig instanceof Uint8Array && supporterSig.length === 64 ? supporterProof : '';
  // A viewer queue's ticket comes last: everything before it is written, empty if need be
  const ticketed = typeof ticket === 'string' && ticket.length > 0 && ticket.length <= MAX_TICKET && /^[!-~]+$/.test(ticket);
  if (looks || proof || ticketed) w.str8('', 255);
  if (looks) writeLook(w, look);
  else if (proof || ticketed) {
    w.u8(LOOK_NONE);
    w.u8(0);
  }
  if (proof || ticketed) {
    w.str16('');
    w.bytes(new Uint8Array(64));
    w.str16(proof);
    w.bytes(proof ? supporterSig : new Uint8Array(64));
    // What we wear, a supporter's: hosts before 1.3.0 stop reading at the supporter's proof
    const items = proof ? (Array.isArray(wears) ? wears : []).filter((item) => validWearItem(item) && !wearNeedsProof(item)).slice(0, MAX_WEARS) : [];
    if (items.length || ticketed) {
      w.u8(items.length);
      for (const item of items) {
        w.str8(item, MAX_WEAR_ITEM);
        w.str16(''); // no proof of its own: no signature either
      }
    }
    // The ticket: hosts before 1.4.1 stop reading at the wears
    if (ticketed) w.str8(ticket, MAX_TICKET);
  }
  return w.done();
}

/** @returns {object|null} */
export function readWelcome(payload) {
  const r = new Reader(payload);
  r.bytes(16); // the guest's nonce, of no use on this connection
  r.bytes(16);
  const connId = r.u32();
  const slot = r.u8();
  const hostName = r.str8();
  const stream = readStreamInfo(r);
  const audio = readAudioHeader(r);
  return r.ok ? { connId, slot, hostName, stream, audio } : null;
}

/** @returns {number} the reason, 0 if the message is too short */
export function readReject(payload) {
  return payload.length > 16 ? payload[16] : 0;
}

/** @returns {object|null} */
export function readState(payload) {
  const r = new Reader(payload);
  const s = {};
  s.seq = r.u32();
  s.stream = readStreamInfo(r);
  s.audio = readAudioHeader(r);
  s.videoConfigId = r.u16();
  s.feedback = readFeedback(r);
  s.mixMode = r.u8();
  s.yourSlot = r.u8();
  const count = r.u8();
  if (!r.ok || count > MAX_GUESTS + 1) return null;
  s.participants = [];
  for (let i = 0; i < count; i++) {
    const p = {};
    p.slot = r.u8();
    p.flags = r.u8();
    p.name = r.str8();
    p.avatar = readBlobRef(r);
    p.controller = r.u8();
    p.media = r.u8();
    p.battery = r.u8();
    // Each their own controller: the player the game sees (1 the host), 0 if none
    p.player = r.u8();
    if (!r.ok) return null;
    p.host = (p.flags & PARTICIPANT_HOST) !== 0;
    p.canControl = (p.flags & PARTICIPANT_CAN_CONTROL) !== 0;
    p.inControl = (p.flags & PARTICIPANT_IN_CONTROL) !== 0;
    p.maySleep = (p.flags & PARTICIPANT_MAY_SLEEP) !== 0;
    s.participants.push(p);
  }
  if (!r.ok) return null;
  s.control = readControl(r);
  if (!s.control) return null;
  // How their controllers look, from hosts that send it; something broken here costs only the looks
  for (const p of s.participants) p.look = { kind: LOOK_NONE };
  s.hasLooks = false;
  if (s.control.has && r.remaining > 0) {
    const count = r.u8();
    const looks = [];
    let fine = r.ok && count <= MAX_GUESTS + 1;
    for (let i = 0; fine && i < count; i++) {
      const slot = r.u8();
      const look = r.ok ? readLook(r) : null;
      fine = !!look;
      if (fine) looks.push([slot, look]);
    }
    if (fine) {
      s.hasLooks = true;
      for (const [slot, look] of looks) {
        for (const p of s.participants) if (p.slot === slot) p.look = look;
      }
      // Whether we may control the host's computer (remote desktop, from 0.9.8)
      if (r.ok && r.remaining > 0) s.desktop = (r.u8() & 1) !== 0;
      if (!r.ok) s.desktop = false;
      // What players wear that everybody sees (from 1.3.0): something broken costs only that
      if (r.ok && r.remaining > 0) readWears(r, s.participants);
      // What the host does not let us do (from 1.4.1): webcam, chat, and whether we came from its queue
      if (r.ok && r.remaining > 0) s.rights = r.u8();
      if (!r.ok) s.rights = 0;
      // Who runs the host's viewer queue for their stream (from 1.4.2), 0 the host itself
      if (r.ok && r.remaining > 0) s.queueManager = r.u8();
      if (!r.ok) s.queueManager = 0;
      return finishState(s);
    }
  }
  if (!r.ok) s.desktop = false;
  return finishState(s);
}

/**
 * The state's last touches: every player's nameplate ('' for none) and the entrance they arrive in ('' for
 * Pop in), the desktop as true or false.
 */
function finishState(s) {
  s.desktop = !!s.desktop;
  s.rights = s.rights | 0;
  s.queueManager = s.queueManager | 0;
  for (const p of s.participants) {
    p.runsQueue = s.queueManager !== 0 && p.slot === s.queueManager;
    if (!Array.isArray(p.wears)) p.wears = [];
    p.plate = wornOf(p.wears, 'plate');
    p.entrance = wornOf(p.wears, 'entrance');
  }
  return s;
}

/** At most this many items worn for each player (coplay protocol.h kMaxWears), each at most this long. */
const MAX_WEARS = 4;
const MAX_WEAR_ITEM = 48;

/**
 * Whether an item worn is one this page knows ("plate:<a nameplate's id>", "entrance:<an entrance's id>":
 * the apps' own or a look's of the looks server's list, by its form; never Pop in, everybody's; coplay
 * ValidWearItem). Drawn once its data is here.
 */
export function validWearItem(item) {
  if (typeof item !== 'string' || item.length > MAX_WEAR_ITEM) return false;
  if (item.startsWith('plate:')) return /^[a-z0-9][a-z0-9-]{0,31}$/.test(item.slice(6));
  if (item.startsWith('entrance:')) return /^[a-z0-9][a-z0-9-]{0,31}$/.test(item.slice(9)) && item !== 'entrance:hello';
  return false;
}

/** Whether an item needs its own ownership proof, a supporter's too: one never sold (Kindred; coplay WearNeedsProof). */
export function wearNeedsProof(item) {
  return item === 'plate:kindred' || item === 'entrance:kindred';
}

/** Of the items worn, the id of the one of `kind` ('plate'); '' for none. */
export function wornOf(wears, kind) {
  const prefix = `${kind}:`;
  for (const item of wears || []) {
    if (item.length > prefix.length && item.startsWith(prefix) && validWearItem(item)) return item.slice(prefix.length);
  }
  return '';
}

/** The session state's items worn (after the desktop byte); something broken leaves every player's as none. */
function readWears(r, participants) {
  const players = r.u8();
  if (!r.ok || players > MAX_GUESTS + 1) return;
  const got = [];
  for (let i = 0; i < players; i++) {
    const slot = r.u8();
    const n = r.u8();
    if (!r.ok || n > MAX_WEARS) return;
    const items = [];
    for (let k = 0; k < n; k++) {
      const item = r.str8();
      if (!r.ok) return;
      if (validWearItem(item)) items.push(item);
    }
    got.push([slot, items]);
  }
  for (const [slot, items] of got) {
    for (const p of participants) if (p.slot === slot) p.wears = items;
  }
}

// ------------------------------------------------------------------ who plays, one at a time
//
// coplay/include/coplay/protocol.h (TurnPolicy, ControlState, ControlRequest). Sent after the
// players of the session state; a host that does not know it sends none: whoever picks up plays.

/** No player: nobody in control, nobody next. */
export const NO_SLOT = 0xff;
/** Whoever picks up while the player in control rests. */
export const TURN_PICK_UP = 0;
/** The host says who plays; with CONTROL_MAY_PASS that player may hand it on. */
export const TURN_HOST_PICKS = 1;
/** Everybody in turn, each for turnMs, or until they pass it on. */
export const TURN_TURNS = 2;
export const CONTROL_MAY_PASS = 1 << 0;
export const CONTROL_PAUSED = 1 << 1;
/** The guests' PS and Share (Create) buttons do not reach the console. */
export const CONTROL_NO_SYSTEM_BUTTONS = 1 << 2;
export const CONTROL_SKIP_ABSENT = 1 << 3;
/** How long a player has to pick up before their turn passes on (CONTROL_SKIP_ABSENT). */
export const TURN_PICK_UP_MS = 60000;
/** The next player is told this long before their turn. */
export const TURN_NOTICE_MS = 30000;
export const CONTROL_PASS_TO = 1;
export const CONTROL_END_TURN = 2;

function noControl(has) {
  return { has, policy: TURN_PICK_UP, flags: 0, holder: NO_SLOT, next: NO_SLOT, turnMs: 0, leftMs: 0, order: [],
    mayPass: false, paused: false, noSystemButtons: false, skipAbsent: false };
}

/** What follows the players: who plays, or null if it is broken. */
function readControl(r) {
  if (r.remaining === 0) return noControl(false);
  const c = noControl(true);
  const policy = r.u8();
  c.flags = r.u8();
  c.holder = r.u8();
  c.next = r.u8();
  c.turnMs = r.u32();
  c.leftMs = r.u32();
  const count = r.u8();
  if (!r.ok || count > MAX_GUESTS + 1) return null;
  for (let i = 0; i < count; i++) c.order.push(r.u8());
  if (!r.ok) return null;
  if (policy <= TURN_TURNS) c.policy = policy;
  else {
    // A way of choosing that comes later: as far as this page can tell, whoever picks up
    c.holder = c.next = NO_SLOT;
  }
  c.mayPass = (c.flags & CONTROL_MAY_PASS) !== 0;
  c.paused = (c.flags & CONTROL_PAUSED) !== 0;
  c.noSystemButtons = (c.flags & CONTROL_NO_SYSTEM_BUTTONS) !== 0;
  c.skipAbsent = (c.flags & CONTROL_SKIP_ABSENT) !== 0;
  return c;
}

/** Hands control on (CONTROL_PASS_TO, to a slot, 0 the host) or ends the own turn (CONTROL_END_TURN). */
export function controlUpFrame(seq, action, slot = 0) {
  const w = new Writer(5);
  w.u8(PT.ControlUp);
  w.u16(seq & 0xffff);
  w.u8(action);
  w.u8(slot & 0xff);
  return w.done();
}

/** The touchpad's size as the console counts it. */
export const TOUCHPAD_WIDTH = 1920;
export const TOUCHPAD_HEIGHT = 1079;

/**
 * A controller state at rest. Sticks are -32768..32767, triggers 0..255.
 * touches: up to two fingers on the touchpad, each {id, x, y}, id -1 = none.
 * motion: null, or {gyro: [x, y, z] in rad/s, accel: [x, y, z] in g, orient: [x, y, z, w]}.
 */
export function emptyPad() {
  return {
    buttons: 0, l2: 0, r2: 0, lx: 0, ly: 0, rx: 0, ry: 0,
    touchIdNext: 0,
    touches: [{ id: -1, x: 0, y: 0 }, { id: -1, x: 0, y: 0 }],
    motion: null,
  };
}

function touchesEqual(a, b) {
  for (let i = 0; i < 2; i++) {
    const p = a[i];
    const q = b[i];
    if (p.id !== q.id || (p.id >= 0 && (p.x !== q.x || p.y !== q.y))) return false;
  }
  return true;
}

function motionEquals(a, b) {
  if (!a || !b) return a === b;
  for (let i = 0; i < 3; i++) if (a.gyro[i] !== b.gyro[i] || a.accel[i] !== b.accel[i]) return false;
  for (let i = 0; i < 4; i++) if (a.orient[i] !== b.orient[i]) return false;
  return true;
}

export function padEquals(a, b) {
  return a.buttons === b.buttons && a.l2 === b.l2 && a.r2 === b.r2 && a.lx === b.lx && a.ly === b.ly
    && a.rx === b.rx && a.ry === b.ry && touchesEqual(a.touches, b.touches) && motionEquals(a.motion, b.motion);
}

export function copyPad(pad) {
  return {
    buttons: pad.buttons, l2: pad.l2, r2: pad.r2, lx: pad.lx, ly: pad.ly, rx: pad.rx, ry: pad.ry,
    touchIdNext: pad.touchIdNext,
    touches: pad.touches.map((t) => ({ id: t.id, x: t.x, y: t.y })),
    motion: pad.motion
      ? { gyro: pad.motion.gyro.slice(), accel: pad.motion.accel.slice(), orient: pad.motion.orient.slice() } : null,
  };
}

export function inputFrame(seq, pad) {
  const w = new Writer(72);
  w.u8(PT.Input);
  w.u32(seq);
  // Motion data only when there is some: most controllers in a browser have none
  w.u8(pad.motion ? 1 : 0);
  w.u32(pad.buttons);
  w.u8(pad.l2);
  w.u8(pad.r2);
  w.i16(pad.lx);
  w.i16(pad.ly);
  w.i16(pad.rx);
  w.i16(pad.ry);
  w.u8(pad.touchIdNext & 0xff);
  for (let i = 0; i < 2; i++) {
    const t = pad.touches[i];
    w.u16(t.id >= 0 ? t.x : 0);
    w.u16(t.id >= 0 ? t.y : 0);
    w.i8(t.id >= 0 ? t.id & 0x7f : -1);
  }
  if (pad.motion) {
    for (let i = 0; i < 3; i++) w.f32(pad.motion.gyro[i]);
    for (let i = 0; i < 3; i++) w.f32(pad.motion.accel[i]);
    for (let i = 0; i < 4; i++) w.f32(pad.motion.orient[i]);
  }
  return w.done();
}

/**
 * Mouse and keyboard: movement and wheel as running totals, keys held as USB HID usages. With
 * remote desktop (km.absolute) the pointer's place over the picture follows, 0..65535 each way.
 */
export function keyMouseFrame(seq, km) {
  const keys = km.keys.slice(0, 16);
  const w = new Writer(29 + keys.length);
  w.u8(PT.KeyMouse);
  w.u32(seq);
  w.u8(km.buttons & 0xff);
  w.u32(km.moveX >>> 0);
  w.u32(km.moveY >>> 0);
  w.u32(km.wheelY >>> 0);
  w.u32(km.wheelX >>> 0);
  w.u8(keys.length);
  for (const k of keys) w.u8(k);
  if (km.absolute) {
    w.u8(1);
    w.u16(Math.max(0, Math.min(65535, Math.round(km.x || 0))));
    w.u16(Math.max(0, Math.min(65535, Math.round(km.y || 0))));
  }
  return w.done();
}

function readPlayerInput(r) {
  return {
    slot: r.u8(),
    buttons: r.u32(),
    l2: r.u8(),
    r2: r.u8(),
    lx: r.i16(),
    ly: r.i16(),
    rx: r.i16(),
    ry: r.i16(),
  };
}

/** What every player is pressing right now, and what the console gets out of it. */
export function readInputs(payload) {
  const r = new Reader(payload);
  const seq = r.u32();
  const count = r.u8();
  if (!r.ok || count > MAX_GUESTS + 1) return null;
  const players = [];
  for (let i = 0; i < count; i++) players.push(readPlayerInput(r));
  const combined = readPlayerInput(r);
  return r.ok ? { seq, players, combined } : null;
}

/**
 * The packets for one picture of the own webcam.
 * @param {number} seq counts up with every picture
 * @param {Uint8Array} jpeg at most MAX_CAM_FRAME bytes
 * @returns {Uint8Array[]}
 */
export function camUpFrames(seq, jpeg) {
  const out = [];
  if (!jpeg.length || jpeg.length > MAX_CAM_FRAME) return out;
  const count = Math.ceil(jpeg.length / CAM_FRAGMENT_SIZE);
  for (let i = 0; i < count; i++) {
    const part = jpeg.subarray(i * CAM_FRAGMENT_SIZE, Math.min(jpeg.length, (i + 1) * CAM_FRAGMENT_SIZE));
    const w = new Writer(part.length + 16);
    w.u8(PT.CamUp);
    w.u32(seq);
    w.u16(i);
    w.u16(count);
    w.u32(jpeg.length);
    w.bytes(part);
    out.push(w.done());
  }
  return out;
}

export function pingFrame({ id, sentUs, want, rtt, controller, media, battery }) {
  const w = new Writer(24);
  w.u8(PT.Ping);
  w.u32(id);
  w.u64(sentUs);
  w.u8(want);
  w.u16(Math.min(0xffff, rtt));
  w.u8(controller);
  w.u8(media);
  w.u8(battery);
  return w.done();
}

/**
 * How the picture arrives and plays here (the app's StatsReport, version 1): tenths of a frame a
 * second and of a millisecond, kbit/s, per thousand; null or a negative number is not known.
 * frameTimes: each picture's time since the one before, in halves of a millisecond, the newest last.
 */
export function statsFrame({ fps, shownFps, kbps, lossPermille, frameTimeMs, jitterMs, decodeMs, framesLost, framesDropped, frameTimes }) {
  const known = (v) => typeof v === 'number' && isFinite(v) && v >= 0;
  const tenths = (v) => (known(v) ? Math.min(0xfffe, Math.round(v * 10)) : STAT_UNKNOWN16);
  const whole32 = (v) => (known(v) ? Math.min(0xfffffffe, Math.round(v)) : STAT_UNKNOWN32);
  const times = (frameTimes || []).slice(-MAX_REPORT_FRAME_TIMES);
  const w = new Writer(32 + times.length);
  w.u8(PT.StatsUp);
  w.u8(1); // version
  w.u16(tenths(fps));
  w.u16(tenths(shownFps));
  w.u32(whole32(kbps));
  w.u16(known(lossPermille) ? Math.min(1000, Math.round(lossPermille)) : STAT_UNKNOWN16);
  w.u16(tenths(frameTimeMs));
  w.u16(tenths(jitterMs));
  w.u16(tenths(decodeMs));
  w.u32(whole32(framesLost));
  w.u32(whole32(framesDropped));
  w.u8(times.length);
  for (const t of times) w.u8(Math.max(0, Math.min(255, t | 0)));
  return w.done();
}

/** @returns {{id: number, sentUs: number}|null} */
export function readPong(payload) {
  const r = new Reader(payload);
  const id = r.u32();
  const sentUs = r.u64();
  return r.ok ? { id, sentUs } : null;
}

/** @returns {object|null} the header, with data: the fragment's bytes */
export function readVideoFragment(payload) {
  const r = new Reader(payload);
  const h = {};
  h.frameSeq = r.u32();
  h.fragIndex = r.u16();
  h.fragCount = r.u16();
  h.flags = r.u8();
  h.framesLost = r.u8();
  h.totalSize = r.u32();
  h.captureMs = r.u32();
  if (!r.ok) return null;
  h.data = r.rest();
  return h;
}

/**
 * Nack packets for the entries, as many per packet as fit.
 * @param {{frameSeq: number, fragments: number[]}[]} entries an empty list of fragments asks for the whole frame
 * @returns {Uint8Array[]}
 */
export function nackFrames(entries) {
  const out = [];
  let w = null;
  let used = 0;
  for (const e of entries) {
    const need = 6 + e.fragments.length * 2;
    if (need > MAX_PAYLOAD) continue;
    if (!w || used + need > MAX_PAYLOAD) {
      if (w) out.push(w.done());
      w = new Writer(256);
      w.u8(PT.Nack);
      used = 0;
    }
    w.u32(e.frameSeq);
    if (e.fragments.length === 0) w.u16(NACK_WHOLE_FRAME);
    else {
      w.u16(e.fragments.length);
      for (const f of e.fragments) w.u16(f);
    }
    used += need;
  }
  if (w) out.push(w.done());
  return out;
}

/** @returns {object|null} */
export function readChat(payload) {
  const r = new Reader(payload);
  const m = {};
  m.seq = r.u32();
  m.upId = r.u32();
  m.slot = r.u8();
  m.flags = r.u8();
  m.timeMs = r.u64();
  m.name = r.str8();
  m.text = r.str16();
  const hasEmbed = r.u8();
  if (!r.ok) return null;
  m.history = (m.flags & CHAT_HISTORY) !== 0;
  m.embed = null;
  if (hasEmbed) {
    const e = {};
    e.url = r.str16();
    e.site = r.str8();
    e.title = r.str8();
    e.description = r.str16();
    e.image = readBlobRef(r);
    if (!r.ok || !e.url) return null;
    m.embed = e;
  } else if (!m.text) return null;
  // The message it answers (the host's numbering), from versions that have replies
  m.reply = r.remaining >= 4 ? r.u32() : 0;
  return m;
}

/**
 * What a guest writes: only its own number, the text and the message it answers (the host's
 * number, 0 for none) count, the host fills in the rest. The reply goes last, so that a host
 * without replies reads the rest as before.
 */
export function chatUpFrame(id, text, reply = 0) {
  const w = new Writer(72 + text.length * 3);
  w.u8(PT.ChatUp);
  w.u32(id);
  w.u32(0);
  w.u8(0);
  w.u8(0);
  w.u64(0);
  w.str8('');
  w.str16(text, MAX_CHAT_TEXT);
  w.u8(0); // no link preview
  w.u32(reply >>> 0);
  return w.done();
}

/** Deletes an own message for everybody (the host's number). */
export function chatDeleteUpFrame(seq) {
  return u32Frame(PT.ChatDeleteUp, seq);
}

// ------------------------------------------------------------------ read marks and reactions in the chat
//
// coplay/include/coplay/protocol.h (ChatReaction, ChatMark, ValidReaction, ApplyChatMark). A host
// that does not know them ignores these packets: the chat works as before, without them.

/** One reaction: an emoji, at most this many bytes of UTF-8 (with its modifiers). */
export const MAX_REACTION_SIZE = 16;
/** Different reactions one player gives one message. */
export const MAX_REACTIONS_PER_PLAYER = 3;
/** Different reactions on one message. */
export const MAX_REACTION_KINDS = 12;
/**
 * ChatMark kinds: how far a player has read (seq, 0 when they left), a reaction given or taken
 * back, or a message its writer (slot) deleted for everybody.
 */
export const MARK_READ = 1;
export const MARK_REACTION = 2;
export const MARK_DELETED = 3;

const utf8 = new TextEncoder();
const fromUtf8 = new TextDecoder('utf-8', { fatal: false });

/** Code points emoji are made of (Unicode's emoji blocks and the few symbols outside them). */
function emojiCodePoint(c) {
  return c === 0xa9 || c === 0xae || c === 0x203c || c === 0x2049 || c === 0x2122 || c === 0x2139 ||
    (c >= 0x2190 && c <= 0x21ff) || (c >= 0x2300 && c <= 0x23ff) || c === 0x24c2 ||
    (c >= 0x25a0 && c <= 0x27bf) || (c >= 0x2900 && c <= 0x297f) || (c >= 0x2b00 && c <= 0x2bff) ||
    c === 0x3030 || c === 0x303d || c === 0x3297 || c === 0x3299 || (c >= 0x1f000 && c <= 0x1faff);
}

/** What joins or changes an emoji: zero width joiner, variation selectors, the keycap. */
function emojiJoiner(c) {
  return c === 0x200d || c === 0xfe0e || c === 0xfe0f || c === 0x20e3;
}

/**
 * Whether text (or its UTF-8 bytes) is one emoji as the app's ValidReaction has it: 1 to 16 bytes
 * of UTF-8 made of emoji code points and what joins them (no letters of any script, spaces,
 * controls or invisible marks), a digit, # or * only as a keycap (1️⃣, #️⃣).
 */
export function validReaction(emoji) {
  const b = typeof emoji === 'string' ? utf8.encode(emoji) : emoji;
  if (!(b instanceof Uint8Array) || b.length === 0 || b.length > MAX_REACTION_SIZE) return false;
  const points = [];
  for (let i = 0; i < b.length;) {
    const c = b[i];
    const n = c < 0x80 ? 1 : (c >> 5) === 0x6 ? 2 : (c >> 4) === 0xe ? 3 : (c >> 3) === 0x1e ? 4 : 0;
    if (n === 0 || i + n > b.length) return false;
    let point = n === 1 ? c : n === 2 ? c & 0x1f : n === 3 ? c & 0x0f : c & 0x07;
    for (let k = 1; k < n; k++) {
      if ((b[i + k] & 0xc0) !== 0x80) return false;
      point = point * 64 + (b[i + k] & 0x3f);
    }
    // The shortest form only (no hidden ASCII in long forms)
    const least = n === 1 ? 0 : n === 2 ? 0x80 : n === 3 ? 0x800 : 0x10000;
    if (point < least || point > 0x10ffff) return false;
    points.push(point);
    i += n;
  }
  let symbol = false;
  for (let i = 0; i < points.length; i++) {
    const c = points[i];
    if ((c >= 0x30 && c <= 0x39) || c === 0x23 || c === 0x2a) {
      // A keycap: the character, perhaps the emoji selector, then the keycap mark
      let k = i + 1;
      if (k < points.length && points[k] === 0xfe0f) k++;
      if (k >= points.length || points[k] !== 0x20e3) return false;
      symbol = true;
      i = k;
    } else if (emojiCodePoint(c)) symbol = true;
    else if (!emojiJoiner(c) || c === 0x20e3) return false;
  }
  return symbol;
}

/** The chat is read up to this message (the host's numbering). */
export function chatSeenFrame(seq) {
  return u32Frame(PT.ChatSeen, seq);
}

// ------------------------------------------------------------------ emotes (coplay protocol.h)

/** The pack everybody has; eight to a pack; one a second of each player; each sent twice, this far apart. */
export const FREE_EMOTE_PACK = 'free';
export const EMOTES_PER_PACK = 8;
export const MAX_EMOTE_PACK = 32;
export const EMOTE_GAP_MS = 1000;
export const EMOTE_REPEAT_MS = 120;

/** Whether this can be a pack's id: 1 to 32 of a-z, 0-9 and -. */
export function validEmotePack(pack) {
  return typeof pack === 'string' && /^[a-z0-9-]{1,32}$/.test(pack);
}

/**
 * EmoteUp: u16 id, str8 pack, u8 index, str16 proof, and with a proof its 64-byte signature (the
 * installation's of emoteChallenge(); a pack other than the free one from a player who is no supporter).
 */
export function emoteUpFrame(id, pack, index, proof = '', sig = null) {
  const proofBytes = proof && sig && sig.length === 64 ? utf8.encode(proof) : new Uint8Array(0);
  const w = new Writer(8 + pack.length + proofBytes.length + 64);
  w.u8(PT.EmoteUp);
  w.u16(id & 0xffff);
  w.str8(pack, MAX_EMOTE_PACK);
  w.u8(index);
  w.u16(proofBytes.length);
  w.bytes(proofBytes);
  if (proofBytes.length) w.bytes(sig);
  return w.done();
}

/** Emote: u8 slot, u16 id, str8 pack, u8 index. @returns {{slot: number, id: number, pack: string, index: number}|null} */
export function readEmote(payload) {
  const r = new Reader(payload);
  const e = { slot: r.u8(), id: r.u16(), pack: r.str8(), index: r.u8() };
  return r.ok && validEmotePack(e.pack) && e.index < EMOTES_PER_PACK ? e : null;
}

/** ClipUp: u16 id, u8 how many seconds were kept. */
export function clipUpFrame(id, seconds) {
  const w = new Writer(4);
  w.u8(PT.ClipUp);
  w.u16(id & 0xffff);
  w.u8(Math.max(1, Math.min(255, Math.round(seconds))));
  return w.done();
}

/** Clip: u8 slot, u16 id, u8 seconds. @returns {{slot: number, id: number, seconds: number}|null} */
export function readClipNews(payload) {
  const r = new Reader(payload);
  const c = { slot: r.u8(), id: r.u16(), seconds: r.u8() };
  return r.ok ? c : null;
}

/** NewKey: u32 number (counts up from 1 with each new key), the invite's new key. @returns {{number: number, secret: Uint8Array}|null} */
export function readNewKey(payload) {
  const r = new Reader(payload);
  const k = { number: r.u32(), secret: r.bytes(16).slice() };
  return r.ok && k.number ? k : null;
}

/** What a guest signs for an emote of a pack it owns: the words, its Hello's nonce, the pack (ownership.cpp EmoteChallenge). */
export function emoteChallenge(nonce, pack) {
  const words = utf8.encode('psrpt-own1 emote pack in this session');
  const name = utf8.encode(pack);
  const m = new Uint8Array(words.length + nonce.length + 1 + name.length);
  m.set(words, 0);
  m.set(nonce, words.length);
  m[words.length + nonce.length] = name.length;
  m.set(name, words.length + nonce.length + 1);
  return m;
}

/** A reaction given or taken back (ChatReactUp: u32 seq, u8 on, str8 emoji). */
export function chatReactUpFrame(seq, emoji, on) {
  const w = new Writer(32);
  w.u8(PT.ChatReactUp);
  w.u32(seq);
  w.u8(on ? 1 : 0);
  w.str8(emoji, MAX_REACTION_SIZE);
  return w.done();
}

/** A ChatMark has arrived. */
export function chatMarkAckFrame(mark) {
  return u32Frame(PT.ChatMarkAck, mark);
}

/**
 * A ChatMark: u32 mark, u8 kind, u8 slot, u32 seq, and for a reaction u8 on and str8 emoji.
 * @returns {{mark: number, kind: number, slot: number, seq: number, on: boolean, emoji: string}|null}
 */
export function readChatMark(payload) {
  const r = new Reader(payload);
  const m = { mark: r.u32(), kind: r.u8(), slot: r.u8(), seq: r.u32(), on: true, emoji: '' };
  if (!r.ok || m.slot > MAX_GUESTS) return null;
  if (m.kind === MARK_READ) return m;
  if (m.kind === MARK_DELETED) return m.seq !== 0 ? m : null;
  if (m.kind !== MARK_REACTION) return null;
  m.on = r.u8() !== 0;
  const emoji = r.bytes(r.u8());
  if (!r.ok || m.seq === 0 || !validReaction(emoji)) return null;
  m.emoji = fromUtf8.decode(emoji);
  return m;
}

/**
 * Who read how far, who reacted how, and what was deleted: read (slot -> seq), reactions
 * (seq -> emoji -> slots), deleted (seqs).
 */
export function newChatMarks() {
  return { read: new Map(), reactions: new Map(), deleted: new Set() };
}

/** Applies a mark (ApplyChatMark); false if it changes nothing. */
export function applyChatMark(marks, m) {
  if (m.kind === MARK_READ) {
    if (m.seq === 0) return marks.read.delete(m.slot);
    if (marks.read.get(m.slot) === m.seq) return false;
    marks.read.set(m.slot, m.seq);
    return true;
  }
  if (m.kind === MARK_DELETED) {
    // Gone with its reactions
    const reacted = marks.reactions.delete(m.seq);
    const fresh = !marks.deleted.has(m.seq);
    marks.deleted.add(m.seq);
    return fresh || reacted;
  }
  let kinds = marks.reactions.get(m.seq);
  if (!kinds) marks.reactions.set(m.seq, (kinds = new Map()));
  let slots = kinds.get(m.emoji);
  if (!slots) kinds.set(m.emoji, (slots = []));
  const at = slots.indexOf(m.slot);
  let changed = false;
  if (m.on && at < 0) {
    slots.push(m.slot);
    changed = true;
  } else if (!m.on && at >= 0) {
    slots.splice(at, 1);
    changed = true;
  }
  if (!slots.length) kinds.delete(m.emoji);
  if (!kinds.size) marks.reactions.delete(m.seq);
  return changed;
}

/** What a mark is about, as the app's guest keys it: a newer mark for the same thing replaces an older one. */
export function chatMarkKey(m) {
  return m.kind === MARK_READ ? `r${m.slot}` : m.kind === MARK_DELETED ? `d${m.seq}` : `x${m.slot}:${m.seq}:${m.emoji}`;
}

export function u32Frame(type, value) {
  const w = new Writer(8);
  w.u8(type);
  w.u32(value);
  return w.done();
}

export function byeFrame(reason = BYE_QUIT) {
  return new Uint8Array([PT.Bye, reason]);
}

export function blobRequestFrame(hash, index) {
  const w = new Writer(16);
  w.u8(PT.BlobRequest);
  w.bytes(hash);
  w.u16(index);
  return w.done();
}

/** @returns {{hash: Uint8Array, index: number}|null} */
export function readBlobRequest(payload) {
  const r = new Reader(payload);
  const hash = r.bytes(8).slice();
  const index = r.u16();
  return r.ok ? { hash, index } : null;
}

/** @returns {object|null} */
export function readBlobChunk(payload) {
  const r = new Reader(payload);
  const c = {};
  c.hash = r.bytes(8).slice();
  c.index = r.u16();
  c.count = r.u16();
  c.totalSize = r.u32();
  if (!r.ok) return null;
  c.data = r.rest();
  return c;
}

export function blobChunkFrame(hash, data, index) {
  const count = Math.ceil(data.length / BLOB_CHUNK_SIZE);
  if (index >= count) return null;
  const offset = index * BLOB_CHUNK_SIZE;
  const w = new Writer(BLOB_CHUNK_SIZE + 24);
  w.u8(PT.BlobChunk);
  w.bytes(hash);
  w.u16(index);
  w.u16(count);
  w.u32(data.length);
  w.bytes(data.subarray(offset, Math.min(data.length, offset + BLOB_CHUNK_SIZE)));
  return w.done();
}

export function voiceUpFrame(seq, opus) {
  const w = new Writer(opus.length + 8);
  w.u8(PT.VoiceUp);
  w.u32(seq);
  w.bytes(opus);
  return w.done();
}

/** @returns {{slot: number, seq: number, data: Uint8Array}|null} */
export function readVoice(payload) {
  const r = new Reader(payload);
  const slot = r.u8();
  const seq = r.u32();
  if (!r.ok || slot > MAX_GUESTS || r.remaining === 0 || r.remaining > MAX_VOICE_FRAME) return null;
  return { slot, seq, data: r.rest() };
}

/** @returns {object|null} one piece of somebody's webcam picture */
export function readCam(payload) {
  const r = new Reader(payload);
  const c = {};
  c.slot = r.u8();
  c.frameSeq = r.u32();
  c.fragIndex = r.u16();
  c.fragCount = r.u16();
  c.totalSize = r.u32();
  if (!r.ok || c.slot > MAX_GUESTS || c.totalSize === 0 || c.totalSize > MAX_CAM_FRAME) return null;
  if (c.fragCount !== Math.ceil(c.totalSize / CAM_FRAGMENT_SIZE) || c.fragIndex >= c.fragCount) return null;
  const expected = c.fragIndex + 1 === c.fragCount ? c.totalSize - c.fragIndex * CAM_FRAGMENT_SIZE : CAM_FRAGMENT_SIZE;
  if (r.remaining !== expected) return null;
  c.data = r.rest();
  return c;
}

export function hashKey(hash) {
  let s = '';
  for (const b of hash) s += b.toString(16).padStart(2, '0');
  return s;
}
