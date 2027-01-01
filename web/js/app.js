// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The page: reads the invite, lets the player join, and puts picture, sound,
// controller, players, webcams and chat together while a session runs. What
// lies on the game picture is the app's, piece by piece: the display (hud.js),
// the stream menu (menu.js), the chat and the options (options.js).

import { Sound } from './audio.js';
import { base64UrlDecode, base64UrlEncode } from './bytes.js';
import { pressDisplay } from './companion/display.js';
import { guestLook } from './companion/guestparts.js';
import { PageCompanion } from './companion/pagehost.js';
import { deviceOf } from './companion/store.js';
import { CAMERA_SIZES, Camera, makeAvatar } from './camera.js';
import { mentions, oneLine, placeRoomReaders, roomReactions, roomRunStarts } from './chatmarks.js';
import { askDelete, chatInputRow, chatMessage, emojiPicker, flashMessage } from './chatview.js';
import { ConnectScreen, connectPhase, connectView, dotPulse, isTalk } from './connectscreen.js';
import { ControllersDialog } from './controllersdialog.js';
import {
  MENU_CAPS, applyControllerPrefs, chosenButtons, comboHeld, controllerPrefEntry, generalPrefEntry, readControllerPrefs,
  readGeneralPrefs, rumbleScale,
} from './controllers.js';
import { DEVICES_KEYS, chosenDevices } from './devices.js';
import { Clips, clipNote, downloadVideo, hideClipNote, shareVideo } from './clip/clips.js';
import { CLIP_GAME, CLIP_LENGTHS, CLIP_LONGEST_ON_PHONE, CLIP_SECONDS, CLIP_VOICE, clipLength, clipWords } from './clip/core.js';
import { CLIP_KEY_USUAL, isKey, keyText } from './clip/key.js';
import { openClipDialog } from './clip/dialog.js';
import { button, el } from './dom.js';
import { GeneralDialog } from './generaldialog.js';
import { PadKeys, cancelDialog, escapeFocused, moveIn, pressFocused, topDialog } from './padnav.js';
import { DualSense } from './dualsense.js';
import { parseFriendLink } from './friends/client.js';
import { FriendsPanel, info } from './friends/panel.js';
import { buttonTip, badgeText, guestActivity, noticeLine, roomOfCard } from './friends/view.js';
import { Hud } from './hud.js';
import { installTooltips } from './tooltip.js';
import { Lobby } from './lobby.js';
import { cleanName, parseInvite } from './meet.js';
import { StreamMenu, icon } from './menu.js';
import { ask, restQuestion } from './setparts.js';
import { OverlayOptions } from './options.js';
import { inputLabel } from './keypad.js';
import { KeysDialog } from './keysdialog.js';
import { MouseAim } from './mouseaim.js';
import { Pad, controllerName } from './pad.js';
import { HUD_KEYS, HUD_PRESETS, PresetSettings } from './presets.js';
import * as P from './proto.js';
import { DEFAULT_ROOMS_URL, LANGUAGES, consoleName, fetchRooms, filterRooms, languageName } from './rooms.js';
import { DesktopControl, KeyMouse, canvasPictureRect } from './keymouse.js';
import { STATS_COMPACT, STATS_DETAILED, STATS_OFF, compactLine, nextLevel } from './statsline.js';
import { WEAK_DEFAULT_PERCENT, WeakNote } from './weaknote.js';
import { MAX_CAM_SIDE, pictureBlob } from './imagecheck.js';
import { hostCheckText } from './hostproof.js';
import { JoinError, Session } from './session.js';
import { Skins, checkSupporterKey } from './skins.js';
import { SupporterProof } from './supporterproof.js';
import { EmoteSounds, ownedPacks } from './emotes.js';
import { emotePackList, wantReleasedPacks } from './emotepacks.js';
import { emoteFeeling, emoteOf, packEarned } from './emotemotion.js';
import { KOFI_SHOP, SessionTally, openSupportNotice, supportNoticeDue, supportNoticeShown } from './supportnotice.js';
import { GameNight, gameNightNote, openGameNight } from './gamenight.js';
import { lengthText } from './recap.js';
import { readSkinFile, shapeForController } from './skinrender.js';
import { GiftSource } from './friends/giftview.js';
import { padBadge, padOf } from './friends/padbadge.js';
import { shownKind } from './padshapes.js';
import { CLOSED, LOOKING, OPEN, RECENT_KEY, UNKNOWN, addJoined, consoleOf, joinedText, keyOf, lookForHost, readRecent,
  removeRecent, replaceKey, roomOfInvite, withNewKey, writeRecent } from './recent.js';
import { TouchControls } from './touch.js';
import { TurnNotes, turnTags, whoPlays } from './turns.js';
import { resolveRoomLink, roomLinkName } from './roomlinks.js';
import { parseRoomCode, resolveRoomCode } from './roomcode.js';
import { DEFAULT_MEET_URL, PAGE_URL } from './servers.js';
import { VoiceDialog } from './voicedialog.js';
import { DEFAULT_VOLUME as PRESS_VOLUME, PressSounds } from './presssounds.js';
import { SkinsDialog } from './skinsdialog.js';
import { StyleDialog, emoteWheelOn } from './styledialog.js';
import { VideoPlayer } from './video.js';
import { Upscaler } from './upscale.js';
import { OwnMusic } from './ownmusic.js';
import { appDownload, appLink, onPhoneOrTablet } from './applink.js';
import { nameplateOf } from './nameplates.js';
import { QueueWait, queueInHash, OVER as QUEUE_OVER } from './queuewait.js';
import { VERSION } from './version.js';

const $ = (id) => document.getElementById(id);
const LOCAL = ['localhost', '127.0.0.1', '[::1]'].includes(location.hostname);
const MAC = /Mac|iPhone|iPad/.test(navigator.platform || navigator.userAgent || '');
// A phone or tablet the apps run on: an invite gets "Open in the app", "Get the app" leads to them
const PHONE = onPhoneOrTablet();
// Somebody trying things out on their own machine can point the page at a list and a
// meeting point of their own: ?rooms=…&meet=… (only there)
const PARAMS = new URLSearchParams(location.search);
const ROOMS_URL = (LOCAL && PARAMS.get('rooms')) || DEFAULT_ROOMS_URL;
const LOCAL_MEET = LOCAL ? PARAMS.get('meet') || '' : '';
// A friends server of one's own, for trying things out on this machine
const LOCAL_FRIENDS = LOCAL ? PARAMS.get('friends') || '' : '';
// Room links of one's own, for trying things out on this machine
const LOCAL_LINKS = LOCAL ? PARAMS.get('links') || '' : '';
const LOCAL_QUEUE = LOCAL ? PARAMS.get('queue') || '' : '';
// A looks server of one's own (players' skins in the room list and on the card), for trying things out on this machine
const LOCAL_LOOKS = LOCAL ? PARAMS.get('looks') || '' : '';
/** What opens the stream menu, as the app names it. */
const MENU_KEY = MAC ? '⌘O' : 'Ctrl+O';
/** After a lost connection the page keeps trying to get back in for this long. */
/** As long as the app tries to get back to the host, one attempt every 2 seconds. */
const REJOIN_MS = 90000;
const REJOIN_PAUSE_MS = 2000;

const ui = {
  front: $('front'),
  landing: $('card-landing'),
  rooms: $('card-rooms'),
  recent: $('recent'),
  recentList: $('recent-list'),
  join: $('card-join'),
  you: $('you'),
  youCard: $('you-card'),
  dock: $('join-dock'),
  message: $('card-message'),
  queue: $('card-queue'),
  stage: $('stage'),
  screen: $('screen'),
  // HQ + spatial's canvas, over the picture's (upscale.js)
  screenSharp: $('screen-sharp'),
  connect: $('connect'),
  asleep: $('asleep'),
  notices: $('notices'),
  caught: $('caught-note'),
  banner: $('banner'),
  handle: $('menu-handle'),
  stats: $('stats'),
  weakNote: $('weak-note'),
  touch: $('touch'),
  chat: $('chat'),
  chatList: $('chat-list'),
};

/** The door of an invite while nothing is known of its host (index.html #join-tile). */
const DOOR_ICON = document.querySelector('#join-tile svg').cloneNode(true);

/** The row to write in (as in the friends' chats) and all emoji for a reaction. */
const roomInput = chatInputRow({
  placeholder: 'Message everybody…',
  label: 'Message everybody',
  maxLength: P.MAX_CHAT_TEXT,
  onSend: (typed, reply) => {
    const text = withEmoji(typed);
    if (!text || !session) return false;
    // Only a message the host has numbered can be answered
    const answers = reply && reply.seq ? reply.seq : 0;
    const id = session.sendChat(text, answers);
    if (!id) return false;
    mySent.add(id);
    addPendingChat(id, text, answers);
    return true;
  },
});
const roomReactPicker = emojiPicker({
  once: true,
  label: 'React',
  onPick: (emoji) => roomReact(roomReactingTo, emoji),
});

/** The same :shortcodes: and faces the app turns into emoji. */
const SHORTCODES = {
  ':smile:': '😄', ':joy:': '😂', ':wink:': '😉', ':heart:': '❤️', ':fire:': '🔥', ':thumbsup:': '👍', ':+1:': '👍',
  ':thumbsdown:': '👎', ':clap:': '👏', ':gg:': '🎮', ':skull:': '💀', ':eyes:': '👀', ':cry:': '😢', ':rage:': '😡',
  ':party:': '🥳', ':trophy:': '🏆', ':100:': '💯', ':rocket:': '🚀', ':ok:': '👌', ':wave:': '👋',
  ':thinking:': '🤔', ':sweat:': '😅', ':cool:': '😎', ':pray:': '🙏',
};
const SHORTCODE_PATTERNS = Object.entries(SHORTCODES)
  .map(([code, emoji]) => [new RegExp(code.replace(/[.*+?^${}()|[\]\\]/g, '\\$&'), 'gi'), emoji]);
const FACES = [
  [/(^|\s):-?\)(?=\s|$)/g, '$1🙂'], [/(^|\s):-?D(?=\s|$)/g, '$1😄'], [/(^|\s);-?\)(?=\s|$)/g, '$1😉'],
  [/(^|\s):-?\((?=\s|$)/g, '$1🙁'], [/(^|\s):-?[pP](?=\s|$)/g, '$1😛'], [/(^|\s)<3(?=\s|$)/g, '$1❤️'],
  [/(^|\s)[xX]D(?=\s|$)/g, '$1😆'],
];
/** One colour per place in the session, so that names are told apart at a glance. */
const SLOT_COLORS = ['#b18cff', '#00f2ff', '#34d399', '#f472b6', '#fbbf24', '#60a5fa', '#fb923c', '#a3e635', '#e879f9'];

let invite = null;
let session = null;
/** The looks server's list asked once for a look's own nameplate in the session (onState). */
let platesAsked = false;
let player = null;
/** Mouse and keyboard for a game on the host's computer, when the host lets this player. */
let keyMouse = null;
let keyMouseAllowed = false;
/** Remote desktop: the host lets this player control its computer (docs/remote-desktop.md). */
let desktop = null;
let desktopAllowed = false;
/** The controller on the screen showed when the fingers went to the host's screen: it comes back after. */
let touchBeforeDesktop = false;
/** Something on the page has the mouse or the keys: the game's mouse, or the host's computer. */
const keysElsewhere = () => !!(keyMouse && keyMouse.on) || !!(desktop && desktop.on);
/** "Disconnect controller" in the menu: the game gets an empty pad from this player, and the others see none. */
let controllerOff = false;
/** What the menu's button shows now, so that it is told only when that changes. */
let controllerOffShown = '';
/** The mouse as a stick of the player's controller (mouseaim.js), and the window where that is set up. */
let mouseAim = null;
let keysDialog = null;
let voiceDialog = null;
let skinsDialog = null;
let controllersDialog = null;
let generalDialog = null;
/** A phone, tablet or second window beside this page (companion/pagehost.js). */
let companion = null;
/** The settings of the windows Controllers and General, as this browser keeps them (controllers.js). */
let cprefs = null;
let gprefs = null;
/** The controller outside the game: before joining, in the page's windows, on the question when leaving. */
const padKeys = new PadKeys();
/**
 * A join under way, while the front page shows it as the app's Join page does: on the card of the
 * room being joined, or under the invite ({seq, from: 'room'|'recent'|'invite', room, key, title,
 * waiting}); null otherwise. joinSeq tells a join that was cancelled meanwhile.
 */
let joining = null;
let joinSeq = 0;
/** The stream menu's buttons were held together (the app opens the menu when they are let go). */
let menuComboHeld = false;
/** The two switches beside the converter (Keyboard & mouse): as the app starts, both on. */
const keySwitches = { keyboard: true, mouseTouch: true };
/** The mouse was given to a menu or the chat and is to be caught again afterwards. */
let catchAgain = false;
let pad = null;
let touch = null;
let hud = null;
/** Just talk: everybody as tiles, as the app's lobby (js/lobby.js). */
let lobby = null;
/**
 * The connecting screen (js/connectscreen.js): up from being let in to the first picture, while the
 * host's console sleeps, with the controller only, and when the connection is lost (connectFailure:
 * {title, text}). connectPeer: who the session was with, for after it is gone.
 */
let connect = null;
let pictureSeen = false;
let connectFailure = null;
let connectPeer = { host: '', stream: null };
/** Just talk shows the lobby; off, the plain view (the stream menu's Lobby switch). Each session starts with it. */
let lobbyOn = true;
// Controller skins (docs/controller-skins.md): this browser's own free colour and Controller shape
// (skins.js; skins are chosen in the app only), the look it goes into a session with, and the others'
// skins that arrived in the session, read and checked
const skins = new Skins();
// A supporter's heart in a session: the looks server's proof for this browser, never the key (supporterproof.js)
const supporterProof = new SupporterProof();

// ------------------------------------------------------------------ emotes (emotes.js)
//
// Somebody's emote at their name and over the picture, with its sound (each person mutes theirs);
// ours from the stream menu, the keys 1 to 8 and the controller (Create held, then the D-pad or a
// face button). The page buys no packs: the free one, every pack for a supporter (its Hello proves it).
const emoteSounds = new EmoteSounds();
/** Whether this session's Hello proved that we support the project. */
let emoteSupporter = false;

function emotePack() {
  let pack = 'free';
  try {
    pack = localStorage.getItem('psrpt.emotePack') || 'free';
  } catch (e) {
    // A browser that keeps nothing: the free pack
  }
  return ownedPacks(emoteSupporter).includes(pack) ? pack : 'free';
}

function chooseEmotePack(pack) {
  try {
    localStorage.setItem('psrpt.emotePack', pack);
  } catch (e) {
    // kept for this visit only
  }
  showEmotePicker();
}

function sendEmote(pack, index) {
  return !!session && ownedPacks(emoteSupporter).includes(pack) && session.sendEmote(pack, index);
}

function onEmote(e) {
  // Your game night counts it: the same feeling from two or more is a moment (highlights.js)
  const sent = emoteOf(e.pack, e.index);
  if (sent && gameNight.running && nightEmotes.length < 64) {
    nightEmotes.push({ id: e.slot + 1, name: emoteFeeling(e.pack, sent.emote.id) || sent.emote.id });
  }
  if (sent) clips.emote(e);
  const known = hud.emote(e);
  if (known) emoteSounds.play(e.pack, known.emote.id);
}

/** What the controller's button held is called, and its face buttons' symbols. */
function emoteHold() {
  const kind = pad ? pad.kind : 0;
  return { holdName: kind === P.CONTROLLER_DUALSENSE ? 'Create' : kind === P.CONTROLLER_DUALSHOCK4 ? 'Share' : 'View',
    padKind: kind === P.CONTROLLER_DUALSENSE || kind === P.CONTROLLER_DUALSHOCK4 ? 'ps' : 'xbox' };
}

function showEmotePicker() {
  if (!menu) return;
  menu.setEmotes(!!session && !!lastState, { owned: ownedPacks(emoteSupporter), packId: emotePack(), soundsOn: emoteSounds.on,
    holdName: emoteHold().holdName, controller: !!(pad && pad.kind) });
}
// A supporter's proof ahead of the first session, so that joining does not wait for it
checkSupporterKey(skins.supporterKey).then((c) => (c.valid ? supporterProof.refresh(skins.supporterKey) : null)).catch(() => {});
// The card after a good session (supportnotice.js): how long and with whom, gathered while it runs
const supportTally = new SessionTally();
let supportPending = null;
let ownLook = { kind: 0 };
/** The Controller shape this session started with: "" (Automatic), "ds", "ds4" or "xb". */
let sessionShape = '';
const peerSkins = new Map(); // hash key of a skin's file -> the skin
function refreshOwnLook() {
  friendsPad();
  skins.ownLook().then((look) => {
    ownLook = look;
  }).catch(() => {
    ownLook = { kind: 0 };
  });
}
let menu = null;
let options = null;
let friends = null;
const hudSettings = new PresetSettings('hud', HUD_KEYS, HUD_PRESETS);
// Only the webcam of who is talking: on by itself on a small screen (a phone), once; what is set later stays
try {
  if (!localStorage.getItem('psrpt.hud.speakerFirst') && Math.min(window.innerWidth, window.innerHeight) < 500) {
    hudSettings.set('cams_speaker', true);
  }
  localStorage.setItem('psrpt.hud.speakerFirst', '1');
} catch (e) {
  // no storage: as it comes
}
const dualsense = new DualSense();
const sound = new Sound();
// The others' controller presses while the display shows the controllers (presssounds.js), in the page's sound
const presses = new PressSounds();
const camera = new Camera();
let avatar = null; // {ref, data}
/** Our picture as a url, for the entrance's stage under Controller skins (made again when it changes). */
let ownPictureOf = { avatar: null, url: '' };
function ownPicture() {
  if (!avatar) return '';
  if (ownPictureOf.avatar !== avatar) {
    if (ownPictureOf.url) URL.revokeObjectURL(ownPictureOf.url);
    ownPictureOf = { avatar, url: URL.createObjectURL(new Blob([avatar.data], { type: 'image/jpeg' })) };
  }
  return ownPictureOf.url;
}
let voiceOn = false;
let micMuted = false;
let deafened = false;
let controllerOnly = false;
let lastState = null;
/** Whether the host shares music in this session, as its last state said: the dock's Music shows then. */
let musicShared = false;
/** What the room's music is now (proto.js readMusicNow, with `at`), from 0.9.8 hosts; null for none. */
let musicNow = null;
/** The host's list (proto.js readMusicList) and its name for choices; null until it is here. */
let musicList = null;
let musicListKey = '';
/** Our own music to the room (ownmusic.js), where the host lets guests; made when first used. */
let ownMusic = null;
let ownMusicTimer = 0;
/** The host has said our own music plays: a later "somebody else's" means another took over. */
let ownConfirmed = false;
/** Who plays when one plays at a time: the notes about one's turn, and the clock that ticks while a turn's runs. */
let turnNotes = new TurnNotes();
let turnTimer = 0;
let feedback = { rumble: 0, trigger: 0, led: 0, player: 0 };
let padTimer = 0;
let slowTimer = 0;
let talkTimer = 0;
// Your game night (gamenight.js): its moments noted every half second while a session runs, the
// buttons each player pressed since the last time, and the evening's pictures once it is over
let nightTimer = 0;
const nightPresses = new Map();
const nightButtons = new Map();
/** The emotes sent since the last half second ({id: slot + 1, name}), ours too. */
const nightEmotes = [];
let nightPending = null;
const gameNight = new GameNight(() => (player ? player.grab(960) : Promise.resolve(null)));
let idleTimer = 0;
let wakeLock = null;
let leaving = false;
let reconnecting = '';
let unread = 0;
let playersKey = ''; // who was drawn last, see showPlayers()
const mySent = new Set();
const blobUrls = new Map(); // picture name -> object URL
const cams = new Map(); // slot -> what is collected of that player's webcam
const camShown = new Map(); // slot -> the pictures on screen, to give their memory back
let statsLast = { at: 0, bytes: 0, shown: 0, fragments: 0, nacks: 0 };
/** "Weak connection" over the picture, by the app's rule (js/weaknote.js). */
let weakNote = new WeakNote();
let numbers = { mbps: '0.0', fps: 0, loss: 0 };
const prefs = { volume: 100, voiceVolume: 100, camSize: 1, camOn: false, mode: 'fit', zoom: 0, noStreams: false, showCams: true, picture: P.PICTURE_AUTO, quality: 'default',
  musicVolume: 70, musicDuck: true, musicMuted: false, pressSounds: true, pressVolume: PRESS_VOLUME };

// ------------------------------------------------------------------ small helpers

function show(card) {
  // Another card: from its top, not from where the list of rooms was scrolled to
  if (card.hidden) window.scrollTo(0, 0);
  for (const c of [ui.landing, ui.join, ui.message, ui.queue]) c.hidden = c !== card;
  ui.front.hidden = false;
  ui.stage.hidden = true;
  connectFailure = null;
  syncConnect();
  // The rooms and "You join as" go with the door for a link and with an invite's card, as on the
  // app's Join page, also while joining (you can keep looking around meanwhile); on the card of a
  // session that has ended they wait
  ui.rooms.hidden = card !== ui.landing && card !== ui.join;
  placeYou();
  if (!ui.rooms.hidden) {
    startRooms();
    startRecent();
    renderRecent();
    showRoomsBrowse();
  } else {
    stopRooms();
    stopRecent();
  }
}

/**
 * Where "You join as" goes, and what the front page is now (a class of #front, for its look):
 * in the card of a friend's invite (view-invite), in a card of its own under a room's invite
 * (view-room) and under the field for a link (view-landing); away on the card of a session that
 * has ended (view-message). Join comes with it under an invite, at the foot of a phone's screen.
 */
function placeYou() {
  const view = !ui.message.hidden ? 'message' : !ui.queue.hidden ? 'queue' : ui.join.hidden ? 'landing' : headRoom() ? 'room' : 'invite';
  for (const v of ['landing', 'invite', 'room', 'message', 'queue']) ui.front.classList.toggle('view-' + v, v === view);
  const slot = view === 'invite' ? $('you-in-invite') : (view === 'queue' && $('you-in-queue')) || $('you-in-card');
  if (ui.you.parentElement !== slot) {
    const hadFocus = ui.you.contains(document.activeElement) ? document.activeElement : null;
    slot.append(ui.you);
    if (hadFocus) hadFocus.focus({ preventScroll: true });
  }
  ui.youCard.hidden = view !== 'landing' && view !== 'room';
  ui.dock.hidden = view !== 'invite' && view !== 'room';
  // In a streamer's queue: who joins and the controller, never a Join of its own (the queue joins)
  ui.you.classList.toggle('in-queue', view === 'queue');
  syncAppLink();
  syncDocked();
}

/**
 * On a phone or tablet, an invite or a room link shown with Join also opens in the app, with the
 * same invite as "controltogether://…" (js/applink.js): under Join and its options, never in their
 * place. Not on a computer, and not without an invite the app could join.
 */
function syncAppLink() {
  const link = PHONE && invite && !ui.join.hidden ? appLink(invite) : '';
  const open = $('join-app-open');
  if (link) open.href = link;
  else open.removeAttribute('href');
  $('join-app').hidden = !link;
}

/** On a phone Join stays at the foot of the screen: the page keeps that much room at its end, and scrolls things clear of it. */
function syncDocked() {
  const docked = !ui.dock.hidden && getComputedStyle(ui.dock).position === 'fixed';
  ui.front.classList.toggle('docked', docked);
  const height = docked ? Math.ceil(ui.dock.getBoundingClientRect().height) : 0;
  document.documentElement.style.setProperty('--dock-h', `${height}px`);
  document.documentElement.style.scrollPaddingBottom = docked ? `${height + 8}px` : '';
}

/**
 * Under an invite on a phone, the public rooms wait behind one button ("Browse public rooms"),
 * so that the invite and its Join come first; on a computer they are there at once, as on the
 * app's Join page. Pressed once, they stay for this invite.
 */
let roomsBrowsed = false;
function showRoomsBrowse() {
  const collapsible = !ui.join.hidden && !roomsBrowsed;
  ui.rooms.classList.toggle('collapsible', collapsible);
  $('rooms-browse').setAttribute('aria-expanded', String(!collapsible));
  $('rooms-title').textContent = ui.join.hidden ? 'Public rooms' : 'Or find a public room';
}

// ------------------------------------------------------------------ sessions joined before

let recent = [];
const recentStatus = new Map(); // key -> OPEN, CLOSED, LOOKING or UNKNOWN
const recentLooking = new Set();
let recentTimer = 0;

function startRecent() {
  if (recentTimer) return;
  renderRecent();
  lookRecent();
  // Whether the hosts share now, asked while the list is seen, as often as the app asks
  recentTimer = setInterval(() => {
    lookRecent();
    renderRecent(); // "Joined … ago" moves on
  }, 15000);
}

function stopRecent() {
  clearInterval(recentTimer);
  recentTimer = 0;
}

function lookRecent() {
  // The invite on the screen too, when it was not joined before: whether its host shares now
  const extra = inviteKey() && invite.text && !recent.some((e) => e.key === inviteKey())
    ? [{ key: inviteKey(), invite: invite.text }] : [];
  for (const entry of [...recent, ...extra]) {
    if (recentLooking.has(entry.key)) continue;
    recentLooking.add(entry.key);
    if (!recentStatus.has(entry.key)) recentStatus.set(entry.key, LOOKING);
    lookForHost(entry, LOCAL).then((result) => {
      recentLooking.delete(entry.key);
      if (recentStatus.get(entry.key) === result) return;
      recentStatus.set(entry.key, result);
      if (recentTimer) renderRecent();
      if (entry.key === inviteKey() && !ui.join.hidden) fillInvite();
    });
  }
}

function saveRecent() {
  remember(RECENT_KEY, writeRecent(recent));
}

/** The line under a recent session's name, as the app says it. */
function recentLine(entry) {
  const parts = [];
  if (entry.host && entry.game) parts.push(`${entry.host} plays ${entry.game}`);
  else if (entry.host && entry.title) parts.push(`Hosted by ${entry.host}`);
  parts.push(joinedText(entry.joined));
  return parts.join(' · ');
}

function recentName(entry) {
  return entry.title || entry.host || 'A friend’s session';
}

const CLOSE_ICON = '<svg width="16" height="16" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2.4" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true" focusable="false"><path d="M6 6l12 12M18 6 6 18"/></svg>';

/** One session joined before, as on the app's Join page. */
function recentCard(entry) {
  const status = recentStatus.has(entry.key) ? recentStatus.get(entry.key) : UNKNOWN;
  const name = recentName(entry);
  const card = el('article', 'room recent-room');
  const main = el('div', 'room-main');

  const badges = el('div', 'badges');
  if (status !== UNKNOWN) {
    const tone = status === OPEN ? ' good' : status === LOOKING ? ' wait' : '';
    badges.append(el('span', 'badge dot' + tone,
      status === OPEN ? 'Open now' : status === LOOKING ? 'Checking…' : 'Not open right now'));
  }
  if (entry.console) badges.append(el('span', 'badge system', consoleName(entry.console)));
  const body = el('div', 'room-body');
  body.append(el('h3', 'room-title', name), el('p', 'room-sub', recentLine(entry)), badges);

  const action = el('div', 'room-action');
  // Also when nobody is seen: a host without a meeting point is only found by trying. While one
  // session is being joined, the Join buttons rest, and this one says how far it is, as in the app
  const here = !!joining && joining.from === 'recent' && joining.key === entry.key;
  const join = button(status === CLOSED ? 'ghost' : 'primary', here ? (joining.waiting ? 'Knocking…' : 'Connecting…') : 'Join',
    () => joinRecent(entry));
  join.disabled = !!joining;
  join.dataset.recent = entry.key + ' join';
  join.setAttribute('aria-label', `Join: ${name}`);
  const forget = button('icon-button small', '', () => {
    recent = removeRecent(recent, entry.key);
    recentStatus.delete(entry.key);
    saveRecent();
    renderRecent();
    const next = ui.recentList.querySelector('button');
    if (next) next.focus();
  });
  forget.innerHTML = CLOSE_ICON;
  forget.dataset.recent = entry.key + ' forget';
  forget.title = 'Remove from this list';
  forget.setAttribute('aria-label', `Remove from this list: ${name}`);
  action.append(join, forget);

  main.append(roomCover({ game: entry.game, title: name, cover: entry.cover }), body, action);
  card.append(main);
  return card;
}

function renderRecent() {
  // Under an invite: the other sessions, for the one who meant another ("Not the session you
  // meant?"); the invite's own is the card above with its Join
  const shown = inviteKey() && !ui.join.hidden ? recent.filter((e) => e.key !== inviteKey()) : recent;
  ui.recent.hidden = shown.length === 0;
  $('recent-title').textContent = ui.join.hidden ? 'Recent sessions' : 'Not the session you meant?';
  $('recent-about').hidden = !ui.join.hidden;
  const active = document.activeElement;
  const focused = active && active.dataset ? active.dataset.recent : undefined;
  ui.recentList.replaceChildren(...shown.map(recentCard));
  if (focused) {
    const again = Array.from(ui.recentList.querySelectorAll('button')).find((b) => b.dataset.recent === focused && !b.disabled);
    if (again) again.focus();
    // Its Join button rests while joining: on to the way out, as in the app
    else if (joining) focusJoinCancel();
  }
}

/** One of the sessions joined before: like a link from a friend, with the invite it had then. */
function joinRecent(entry) {
  if (joining) return;
  const parsed = parseInvite(entry.invite, LOCAL);
  if (!parsed) return;
  invite = parsed;
  invite.text = entry.invite;
  invite.recent = entry;
  try {
    sessionStorage.setItem('psrpt.invite', entry.invite);
  } catch (e) {
    // only for this visit, then
  }
  join({ from: 'recent', key: entry.key, title: entry.title || '' });
}

// ------------------------------------------------------------------ public rooms

let roomList = [];
let roomTimer = 0;
let roomPoll = 15000;
let roomsLoading = false;
let roomsReadAt = 0; // when the list was last read, for "Updated …"
let roomsDrawn = { list: null, key: '' }; // what the cards show now, see renderRooms()

function startRooms() {
  if (roomTimer) return;
  refreshRooms();
  roomTimer = setInterval(refreshRooms, roomPoll);
}

function stopRooms() {
  clearInterval(roomTimer);
  roomTimer = 0;
}

async function refreshRooms() {
  if (roomsLoading) return;
  roomsLoading = true;
  // Never switched off while it reads, so that the focus stays on it
  const refresh = $('rooms-refresh');
  refresh.classList.add('loading');
  refresh.setAttribute('aria-busy', 'true');
  showRoomsUpdated();
  try {
    const answer = await fetchRooms(ROOMS_URL);
    roomList = answer.rooms;
    roomsReadAt = Date.now();
    $('rooms-problem').hidden = true;
    if (answer.poll !== roomPoll && roomTimer) {
      roomPoll = answer.poll;
      clearInterval(roomTimer);
      roomTimer = setInterval(refreshRooms, roomPoll);
    }
  } catch (e) {
    const problem = $('rooms-problem');
    // In plain words; what went wrong exactly is for the pointer and the console
    problem.textContent = 'The list of public rooms could not be read right now. The page tries again by itself; Refresh tries at once.';
    problem.title = e && e.message ? e.message : '';
    problem.hidden = false;
    console.warn('public rooms:', e);
  } finally {
    roomsLoading = false;
    refresh.classList.remove('loading');
    refresh.removeAttribute('aria-busy');
    showRoomsUpdated();
  }
  renderRooms();
}

/** "Updated …", as over the app's list: when the list was last read. */
function showRoomsUpdated() {
  const minutes = Math.floor((Date.now() - roomsReadAt) / 60000);
  $('rooms-updated').textContent = roomsReadAt ? (minutes < 1 ? 'Updated just now' : `Updated ${minutes} min ago`)
    : roomsLoading ? 'Loading…' : '';
}

/**
 * How a room is played and how one gets in: the Host page's words (Who controls, Who gets in),
 * with the line that says what each means, as the app's room cards have them.
 */
const CONTROL = {
  all: ['Together', 'Everybody\'s buttons count at the same time.'],
  turns: ['One at a time', 'Whoever moves takes over; the others rest.'],
  host: ['Only me', 'Only the host plays; the others watch.'],
  each: ['Each their own', 'Every player is a player of their own. For games with local multiplayer.'],
};
const POLICY = {
  ask: ['Ask to join', 'The host lets each player in first.'],
  watch: ['Join as viewers', 'You watch until the host lets you play.'],
  open: ['Join and play', 'No asking: you play right away.'],
};

/** A badge with the line that says what it means, for the pointer and for screen readers. */
function badge(cls, [text, line]) {
  const b = el('span', cls, text);
  b.title = line;
  b.setAttribute('aria-description', line);
  return b;
}

/** How long a room has been open, as the app says it. */
function openFor(seconds) {
  const minutes = Math.floor(seconds / 60);
  if (minutes < 1) return 'just opened';
  if (minutes < 60) return `open for ${minutes} min`;
  const hours = Math.floor(minutes / 60);
  return minutes % 60 ? `open for ${hours} h ${minutes % 60} min` : `open for ${hours} h`;
}

/** The line under a room's title: who hosts, what is played, for how long. */
function roomLine(room) {
  const who = room.game ? `${room.host} plays ${room.game}` : `Hosted by ${room.host}`;
  return room.since > 0 ? `${who} · ${openFor(room.since)}` : who;
}

/**
 * The game as it is now where the host sends pictures, otherwise the game's cover where the
 * host's app found one, otherwise its initial on the brand gradient.
 */
function roomCover(room) {
  const cover = el('div', 'cover', initialOf(room.game || room.title || '?'));
  cover.setAttribute('aria-hidden', 'true');
  // The game's name over its picture, where the picture is wide (a room's invite)
  if (room.game) cover.append(el('span', 'gname', room.game));
  if (room.cover) {
    // Only ever Sony's image server (rooms.js), as the page's Content-Security-Policy says
    const img = el('img');
    img.alt = '';
    img.decoding = 'async';
    img.addEventListener('error', () => img.remove());
    img.src = room.cover;
    cover.append(img);
  }
  if (room.picture) {
    livePicture(room.picture).then((address) => {
      if (!address) return;
      const img = el('img', 'live-picture');
      img.alt = '';
      img.src = address;
      const badge = el('span', 'live-badge', 'Live');
      badge.prepend(el('i'));
      cover.classList.add('live');
      cover.append(img, badge);
      // Over the picture, the game's cover small in the corner: which game it is
      if (room.cover) {
        const small = el('img', 'cover-badge');
        small.alt = '';
        small.decoding = 'async';
        small.addEventListener('error', () => small.remove());
        small.src = room.cover;
        cover.append(small);
      }
    });
  }
  return cover;
}

/** The first letter of a name, as the app's pictures without a picture show it (a whole emoji, not half of one). */
function initialOf(name) {
  const first = Array.from(String(name || '').trim())[0] || '?';
  return first.toUpperCase();
}

/** The players of a room as small circles: up to five, or four and "+N". */
const FACE_COLOURS = ['#a77bff', '#f472b6', '#34d399', '#fbbf24', '#60a5fa', '#fb923c'];

function roomFaces(room) {
  const row = el('span', 'faces');
  row.setAttribute('aria-hidden', 'true');
  const many = room.initials.length > 5;
  const shown = many ? room.initials.slice(0, 4) : room.initials;
  shown.forEach((initial, i) => {
    const face = el('span', 'face', initial);
    face.style.background = FACE_COLOURS[i % FACE_COLOURS.length];
    const address = room.faces[i];
    if (address) {
      livePicture(address).then((picture) => {
        if (!picture) return;
        const img = el('img');
        img.alt = '';
        img.src = picture;
        face.append(img);
      });
    }
    row.append(face);
  });
  if (many) row.append(el('span', 'face more', `+${room.initials.length - 4}`));
  return row;
}

/**
 * Room pictures as blob: addresses, one fetch for each picture (its address names the
 * room and when the picture was taken). Fetched rather than loaded by an <img>, so that
 * the list may live on any server without widening the page's Content-Security-Policy;
 * the list answers with Access-Control-Allow-Origin as for the list itself.
 */
const roomPictures = new Map();

function livePicture(address) {
  if (roomPictures.has(address)) return roomPictures.get(address);
  const promise = (async () => {
    try {
      const reply = await fetch(address, { credentials: 'omit' });
      if (!reply.ok) return '';
      const file = await reply.blob();
      if (file.type !== 'image/jpeg' || file.size > 64 * 1024) return '';
      const blob = pictureBlob(new Uint8Array(await file.arrayBuffer()));
      return blob ? URL.createObjectURL(blob) : '';
    } catch {
      return '';
    }
  })();
  roomPictures.set(address, promise);
  // The newest few dozen are enough: a room's next picture has another address
  while (roomPictures.size > 60) {
    const [oldest] = roomPictures.keys();
    const old = roomPictures.get(oldest);
    roomPictures.delete(oldest);
    old.then((url) => { if (url) URL.revokeObjectURL(url); });
  }
  return promise;
}

/** What kind of room it is: what the game runs on, its language, how it is played, how one gets in, whether browsers can come. */
function fillBadges(badges, room) {
  badges.replaceChildren();
  // A friend's session (from a join card) says less than a public room: no language, no Twitch
  if (room.lang !== undefined) badges.append(el('span', 'badge', languageName(room.lang)));
  if (CONTROL[room.control]) badges.append(badge('badge play', CONTROL[room.control]));
  if (POLICY[room.policy]) {
    badges.append(room.talk && room.policy !== 'ask' ? el('span', 'badge door', 'Join and talk') : badge('badge door', POLICY[room.policy]));
  }
  if (room.console) badges.prepend(el('span', 'badge system', consoleName(room.console)));
  if (room.web) badges.append(el('span', 'badge web', 'Browsers welcome'));
  // The host is live on Twitch: not the same as the "Live" picture of the game
  if (room.twitch && room.twitch.length) {
    const live = el('span', 'badge twitch', room.twitch.length > 1 ? `${room.twitch.length} on Twitch` : 'On Twitch');
    live.prepend(el('i'));
    badges.prepend(live);
  }
  return badges;
}

/** One room of the list, as on the app's Join page. */
function roomCard(room) {
  const can = room.web && room.compatible && !room.full;
  const card = el('article', 'room');
  const main = el('div', 'room-main');

  const body = el('div', 'room-body');
  const title = el('h3', 'room-title', room.title);
  if (room.supporter) {
    // Its host supports the project (the list checked the key): a heart, as next to names in a session
    title.replaceChildren(el('span', 'room-title-text', room.title));
    const heart = el('span', 'room-heart', '♥');
    heart.title = 'Hosted by a supporter of the project';
    heart.setAttribute('role', 'img');
    heart.setAttribute('aria-label', 'Hosted by a supporter of the project');
    title.classList.add('supporter');
    title.append(heart);
  }
  body.append(title, el('p', 'room-sub', roomLine(room)), fillBadges(el('div', 'badges'), room));

  // Who plays (their pictures, or their initials where they have none) and how many, of how many
  const players = el('div', 'room-players' + (room.full ? ' full' : ''));
  const count = el('b', '', `${room.players} / ${room.max}`);
  const label = el('span', 'players-word', 'players');
  const line = el('span', 'players-count');
  if (!room.initials.length) {
    // An older host says how many only
    line.append(el('span', 'people'));
  } else {
    players.append(roomFaces(room));
  }
  line.append(count, label);
  line.setAttribute('aria-hidden', 'true');
  players.append(line, el('span', 'sr-only', `${room.players} of ${room.max} players${room.full ? ', full' : ''}`));

  const action = el('div', 'room-action');
  // The other rooms' Join buttons rest while one is being joined, as in the app
  const here = !!joining && joining.from === 'room' && joining.room === room.invite;
  const join = button(can ? 'primary' : 'ghost', room.full ? 'Full' : here ? (joining.waiting ? 'Knocking…' : 'Connecting…') : 'Join',
    () => joinRoom(room));
  join.disabled = !can || !!joining;
  join.dataset.room = room.invite;
  join.setAttribute('aria-label', `${room.full ? 'Full' : 'Join'}: ${room.title}`);
  action.append(join);
  for (const login of room.twitch.slice(0, 3)) {
    const watch = el('a', 'watch-twitch', room.twitch.length > 1 ? `Watch ${login}` : 'Watch on Twitch');
    watch.href = `https://www.twitch.tv/${login}`;
    watch.target = '_blank';
    watch.rel = 'noopener noreferrer';
    watch.setAttribute('aria-label', `${login} on Twitch`);
    action.append(watch);
  }
  if (!room.compatible || !room.web) {
    action.append(el('small', 'room-note', !room.compatible ? 'Needs another version of the app' : 'App only'));
  }

  // The host's controller in their look, in front of the game's cover (friends/padbadge.js)
  const cover = roomCover(room);
  const pad = padOf(room.pad);
  if (pad) {
    const box = el('div', 'room-cover-box');
    const badge = padBadge(looksSource(), pad, 50);
    badge.classList.add('room-pad');
    box.append(cover, badge);
    main.append(box, body, players, action);
  } else main.append(cover, body, players, action);
  card.append(main);
  // Knocking: who we wait for, and a way out, on the room's own card
  if (here) {
    const strip = waitStrip(joining.mic ? 'Your browser asks for the microphone…' : !joining.waiting ? 'Looking for the host…'
      : room.host ? `Waiting for ${room.host} to let you in…` : `Waiting for the host of "${room.title}" to let you in…`,
    joining.mic ? 'Allow it to talk with the others, or block it to only listen.'
      : joining.waiting && room.host ? `${room.host} sees your name. You can keep looking around meanwhile.` : '');
    strip.cancel.dataset.room = room.invite + ' cancel';
    card.classList.add('joining');
    card.append(strip.el);
  }
  return card;
}

/**
 * What happens while joining, as the app shows it on the room's card or under the invite: the
 * small dot pulse, one line (and one more while knocking), and Cancel.
 */
function waitStrip(title, line = '') {
  const strip = el('div', 'wait-strip');
  strip.append(dotPulse());
  const text = el('div', 'wait-text');
  text.setAttribute('role', 'status');
  text.append(el('b', '', title));
  if (line) text.append(el('span', '', line));
  const cancel = button('ghost small join-cancel', 'Cancel', cancelJoin);
  strip.append(text, cancel);
  return { el: strip, cancel };
}

/** Filters: a small window under its button, or a sheet from the foot of a phone's screen. */
function openRoomsSheet() {
  const sheet = $('rooms-sheet');
  if (sheet.open) return;
  if (matchMedia('(max-width: 639px)').matches) sheet.showModal();
  else {
    // Under its button, inside the row
    const button = $('rooms-filters');
    const row = $('rooms-find');
    sheet.style.left = `${Math.max(0, Math.min(button.offsetLeft, row.clientWidth - 300))}px`;
    sheet.style.right = 'auto';
    sheet.show();
  }
  $('rooms-filters').setAttribute('aria-expanded', 'true');
  padKeys.settle();
  const first = sheet.querySelector('select, input');
  if (first) first.focus();
}

/** @param {boolean} [refocus] the focus goes back to Filters (not when a click elsewhere closed it) */
function closeRoomsSheet(refocus = true) {
  const sheet = $('rooms-sheet');
  if (!sheet.open) return;
  sheet.close();
  $('rooms-filters').setAttribute('aria-expanded', 'false');
  if (refocus) $('rooms-filters').focus();
}

/** Whether a pointer event lies inside an element's box (for the backdrop of a modal sheet, which is the sheet itself). */
function insideBox(n, e) {
  const r = n.getBoundingClientRect();
  return e.clientX >= r.left && e.clientX <= r.right && e.clientY >= r.top && e.clientY <= r.bottom;
}

/** Every room again: no words, any language, full ones and those that ask. */
function showAllRooms() {
  $('rooms-search').value = '';
  $('rooms-lang').value = '';
  $('rooms-console').value = '';
  $('rooms-hide-full').checked = false;
  $('rooms-open-only').checked = false;
  $('rooms-twitch-only').checked = false;
  closeRoomsSheet();
  renderRooms();
  $('rooms-search').focus();
}

/** The shape of a room while the list is read the first time, so that nothing jumps when it comes. */
function roomSkeleton() {
  const card = el('article', 'room skeleton');
  card.setAttribute('aria-hidden', 'true');
  const main = el('div', 'room-main');
  const cover = el('div', 'cover');
  const body = el('div', 'room-body');
  body.append(el('span', 'skeleton-line wide'), el('span', 'skeleton-line'), el('span', 'skeleton-line short'));
  main.append(cover, body);
  card.append(main);
  return card;
}

/** How many of the choices behind Filters leave rooms out (on a phone also language, console and order). */
function filtersOn() {
  let n = ['rooms-hide-full', 'rooms-open-only', 'rooms-twitch-only'].filter((id) => $(id).checked).length;
  if ($('rooms-sheet-choices').contains($('rooms-choices'))) {
    n += ['rooms-lang', 'rooms-console'].filter((id) => $(id).value).length + ($('rooms-order').value !== '0' ? 1 : 0);
  }
  return n;
}

function renderRooms() {
  const list = $('rooms-list');
  const filters = {
    search: $('rooms-search').value,
    lang: $('rooms-lang').value,
    system: $('rooms-console').value,
    hideFull: $('rooms-hide-full').checked,
    openOnly: $('rooms-open-only').checked,
    twitchOnly: $('rooms-twitch-only').checked,
    sort: Number($('rooms-order').value) || 0,
  };
  const on = filtersOn();
  $('rooms-filters-count').textContent = on ? String(on) : '';
  $('rooms-filters-count').hidden = !on;
  $('rooms-filters').setAttribute('aria-label', on ? `Filters, ${on} on` : 'Filters');
  // A room on the list may be the invite on the screen: its card shows what the list says of it
  if (!ui.join.hidden && invite && !invite.room) fillInvite();
  // Nothing new: the cards stay. Leaving the search field says "change" once more, and a list
  // drawn anew under the pointer would swallow the click on one of its buttons.
  const joinKey = joining ? [joining.from, joining.room, joining.waiting, !!joining.mic] : null;
  const failed = !$('rooms-problem').hidden;
  const key = JSON.stringify([roomsReadAt, filters, joinKey, failed]);
  if (roomsDrawn.list === roomList && roomsDrawn.key === key) return;
  const shown = filterRooms(roomList, filters);
  // The room being joined says so on its own card while it is in the list; otherwise it is said under the invite
  roomsDrawn = { list: roomList, key, joiningShown: !!joining && joining.from === 'room' && shown.some((r) => r.invite === joining.room) };
  $('rooms-count').textContent = !roomsReadAt ? ''
    : shown.length === roomList.length ? (roomList.length === 1 ? '1 room' : `${roomList.length} rooms`) : `${shown.length} of ${roomList.length}`;
  $('rooms-browse-count').textContent = !roomsReadAt ? '' : `${roomList.length} open`;
  // The list is drawn anew every few seconds: the keys find the same room's button again
  const focused = list.contains(document.activeElement) ? document.activeElement.dataset.room || '' : null;
  const items = shown.map(roomCard);
  // Read for the first time: the shape of a few rooms, unless the list could not be read
  if (!roomsReadAt && !failed) items.push(roomSkeleton(), roomSkeleton(), roomSkeleton());
  list.setAttribute('aria-busy', String(!roomsReadAt && !failed));
  if (!shown.length && roomsReadAt) {
    items.push(el('div', 'rooms-empty', roomList.length
      ? 'No room matches. Try other words, another language, or show all rooms.'
      : 'No public rooms right now. Anybody with the app can host one.'));
  }
  // Rooms the search and the filters leave out, and a way to see them all
  const hidden = roomList.length - shown.length;
  if (hidden > 0) {
    items.push(button('ghost small rooms-show-all', `${hidden} ${hidden === 1 ? 'room' : 'rooms'} hidden by your filters · show all`, showAllRooms));
  }
  list.replaceChildren(...items);
  if (focused !== null) {
    const again = Array.from(list.querySelectorAll('button')).find((b) => (b.dataset.room || '') === focused && !b.disabled);
    if (again) again.focus();
    // A Join button that rests while joining: on to the way out, as in the app
    else if (joining) focusJoinCancel();
    else $('rooms-search').focus();
  }
  showInviteWait();
}

/** A room from the list: like a link from a friend, to its host. */
function joinRoom(room) {
  if (joining) return;
  let text = room.invite;
  // A meeting point of one's own, for trying things out on this machine
  if (LOCAL_MEET && !text.includes('?meet=')) text += '?meet=' + LOCAL_MEET;
  const parsed = parseInvite(text, LOCAL);
  if (!parsed) return;
  invite = parsed;
  invite.text = text;
  invite.room = room;
  try {
    sessionStorage.setItem('psrpt.invite', text);
  } catch (e) {
    // only for this visit, then
  }
  join({ from: 'room', room: room.invite, title: room.title });
}

/**
 * A friend's session from their status or an invite in a chat: joined like a room from the
 * list, with the page's link of it where the host's app gave one (the app joins at once too).
 */
function joinFriendRoom(card, name) {
  if (joining) return;
  if (session || !ui.stage.hidden) {
    info('You are in a session', `Leave this session first, then join ${card.title || 'your friend\'s'}.`);
    return;
  }
  let text = card.web || card.invite;
  if (LOCAL_MEET && !text.includes('?meet=')) text += '?meet=' + LOCAL_MEET;
  const parsed = parseInvite(text, LOCAL);
  if (!parsed) return;
  invite = parsed;
  invite.text = text;
  // What the join card says, in the place of a public room's card
  invite.room = roomOfCard(card, name);
  try {
    sessionStorage.setItem('psrpt.invite', text);
  } catch (e) {
    // only for this visit, then
  }
  join();
}

/** What the Friends buttons show: a pink number for what is new, a green dot when friends are online. */
function showFriendsCount(news, online) {
  const badge = $('friends-badge');
  badge.hidden = news <= 0 && online <= 0;
  badge.classList.toggle('dot', news <= 0);
  badge.textContent = news > 0 ? badgeText(news) : '';
  const tip = buttonTip(news, online);
  $('friends-button').title = tip;
  $('friends-button').setAttribute('aria-label', tip);
  if (menu) menu.setFriends(news, online, tip);
}

/**
 * A friend link opened in the page ("#f=…") or a click on a notification ("#friends", or
 * "#friends=<chat>" for a friend's or a group's chat): taken out of the address, as an invite
 * is. {link, chat} (both "" for the friends alone), or null.
 */
function friendsAddress() {
  const hash = location.hash;
  const chat = /^#friends=([A-Za-z0-9_-]{1,64})$/.exec(hash);
  if (!hash.startsWith('#f=') && hash !== '#friends' && !chat) return null;
  try {
    history.replaceState(null, '', location.pathname + location.search);
  } catch (e) {
    // a file opened from disk
  }
  if (chat) return { link: '', chat: chat[1] };
  // The link as it was opened, for the field it goes into
  return { link: hash.startsWith('#f=') ? location.origin + location.pathname + hash : '', chat: '' };
}

function openFriends(where) {
  if (where.link) friends.showLink(where.link);
  else friends.show(where.chat);
}

function openFriendsFromAddress() {
  const where = friendsAddress();
  if (where === null) return false;
  openFriends(where);
  return true;
}

/** The name and picture friends see: the ones of "You join as". */
function friendsProfile() {
  if (friends) friends.setProfile($('join-name').value.trim() || recall('psrpt.name'), avatar ? avatar.data : null);
}

/**
 * The controller friends see next to the name (friends/pad.js): this page's free colour on its
 * shape (Automatic: the PS4 or the Xbox one where only that one has a colour of its own), none
 * without one. Skins are the app's (docs/controller-skins.md).
 */
function friendsPad() {
  showOwnPad();
  if (friends) friends.setPad(ownPad());
}

/**
 * "You join as": your controller as your friends see it (this page's colour on its shape) where the controller's
 * sign stands, tilted as in their friends list (the app's You play as shows it too); the sign without a colour.
 */
function showOwnPad() {
  const icon = document.querySelector('#pad-status .status-icon');
  if (!icon) return;
  if (!icon.sign) icon.sign = icon.firstElementChild;
  const pad = ownPad();
  const key = JSON.stringify(pad);
  if (icon.dataset.pad === key) return;
  icon.dataset.pad = key;
  icon.classList.toggle('own-pad', !!pad);
  if (pad) {
    icon.replaceChildren(padBadge(null, pad, 34));
    icon.title = 'Your controller, as your friends see it';
  } else {
    icon.replaceChildren(...(icon.sign ? [icon.sign] : []));
    icon.title = '';
  }
}

/** This page's own controller (friends/pad.js): its free colour on its shape, or null. */
function ownPad() {
  const mine = skins.mine;
  if (!mine) return null;
  const xb = skins.ownColour('xb');
  const ds4 = skins.ownColour('ds4');
  const shape = skins.shape || (xb && !ds4 ? 'xb' : ds4 && !xb ? 'ds4' : 'ds');
  return { kind: 'colour', colour: mine.slice(7), own: shape === 'xb' ? xb : shape === 'ds4' ? ds4 : '', shape };
}

/**
 * The page on a home screen, like an app: where the browser can install it (Chrome, Edge), the
 * foot of the page gets a button for it; on an iPhone or iPad only the Share menu can, so a
 * line says how. Not when the page already runs installed.
 */
function offerInstall() {
  const button = $('install');
  const how = $('install-how');
  if (!button || !how) return;
  const installed = navigator.standalone === true
    || ['standalone', 'fullscreen', 'minimal-ui'].some((mode) => matchMedia(`(display-mode: ${mode})`).matches);
  if (installed) return;
  let offer = null;
  window.addEventListener('beforeinstallprompt', (e) => {
    e.preventDefault(); // not the browser's own bar: the button, when the player wants it
    offer = e;
    button.hidden = false;
  });
  button.addEventListener('click', () => {
    if (!offer) return;
    const asked = offer;
    offer = null;
    button.hidden = true;
    asked.prompt();
  });
  window.addEventListener('appinstalled', () => {
    button.hidden = true;
  });
  // iPadOS says it is a Mac; a Mac has no touch screen
  const apple = /iPad|iPhone|iPod/.test(navigator.userAgent) || (navigator.platform === 'MacIntel' && navigator.maxTouchPoints > 1);
  if (apple) how.hidden = false;
}

/** Something the player has to know, at the top of the picture for a few seconds. */
function notice(text) {
  const n = el('div', 'notice', text);
  ui.notices.append(n);
  while (ui.notices.children.length > 3) ui.notices.firstElementChild.remove();
  setTimeout(() => n.remove(), 7700);
}

/**
 * A session has ended without the player leaving: what happened, OK, and Join again, which
 * joins the same invite at once, as the app's card says it.
 * @param {boolean} [bad] something went wrong (red), rather than simply being over
 */
function message(title, text, retryLabel = 'Join again', bad = true) {
  $('message-title').textContent = title;
  $('message-text').textContent = text;
  $('message-text').classList.toggle('problem', bad);
  $('message-retry').textContent = retryLabel;
  show(ui.message);
  $('message-retry').focus();
}

/**
 * Something on the page has the keys and the controller right now, as the stream menu has in the
 * app: the menu, arranging the display, the question when leaving, and a window of the page.
 */
function grabbed() {
  return !!(menu && (menu.open || menu.closing)) || !!(hud && hud.editing) || !!topDialog();
}

/** The keyboard is not the game's: somebody writes, or a window of the page is open. */
function typing() {
  const a = document.activeElement;
  const field = !!(a && (a.tagName === 'INPUT' || a.tagName === 'TEXTAREA' || a.tagName === 'SELECT')
    && a.type !== 'checkbox' && a.type !== 'range');
  return field || $('keys').open || grabbed() || !ui.chat.hidden || !!(options && options.isOpen)
    || !!(friends && friends.isOpen);
}

function remember(key, value) {
  try {
    localStorage.setItem(key, String(value));
  } catch (e) {
    // not kept, then
  }
}

function recall(key, fallback = '') {
  try {
    const v = localStorage.getItem(key);
    return v === null ? fallback : v;
  } catch (e) {
    return fallback;
  }
}

function forget(key) {
  try {
    localStorage.removeItem(key);
  } catch (e) {
    // was not there
  }
}

function playerId() {
  let stored = null;
  try {
    stored = sessionStorage.getItem('psrpt.player');
  } catch (e) {
    stored = null;
  }
  if (stored && /^[0-9a-f]{16}$/.test(stored)) {
    return new Uint8Array(stored.match(/../g).map((h) => parseInt(h, 16)));
  }
  const id = crypto.getRandomValues(new Uint8Array(8));
  id[0] |= 1;
  try {
    sessionStorage.setItem('psrpt.player', Array.from(id, (b) => b.toString(16).padStart(2, '0')).join(''));
  } catch (e) {
    // private mode: a new one after every reload, which only costs the old place
  }
  return id;
}

// ------------------------------------------------------------------ the invite

function readInvite() {
  let text = location.hash.length > 1 ? location.hash : '';
  if (text) {
    // Out of the address bar: a link in a screenshot or a stream lets anybody in
    try {
      sessionStorage.setItem('psrpt.invite', text);
    } catch (e) {
      // then it stays where it is
    }
    try {
      history.replaceState(null, '', location.pathname + location.search);
    } catch (e) {
      // a file opened from disk
    }
  } else {
    try {
      text = sessionStorage.getItem('psrpt.invite') || '';
    } catch (e) {
      text = '';
    }
  }
  if (!text) return null;
  // A streamer's viewer queue without a room link (docs/viewer-queue.md)
  const queue = queueInHash(text);
  if (queue) return { queue };
  // A supporter's room link: looked up first (openRoomLink())
  const room = roomLinkName(text);
  if (room) return { roomLinkName: room };
  const parsed = parseInvite(text, LOCAL);
  // What the list of sessions joined before keeps
  if (parsed) parsed.text = text.trim();
  // Something else behind the "#": a link cut short, say. Said at the field for a link
  else return { broken: text };
  return parsed;
}

// ------------------------------------------------------------------ a streamer's viewer queue

/** The queue we wait in (docs/viewer-queue.md, js/queuewait.js), its id, its room link's name, the ticket to join with. */
let queueWait = null;
let queueId = '';
let queueLinkName = '';
let queueTicket = '';
/** The one the session was joined with, or '': a connection that breaks comes back with it. */
let turnTicket = '';
/** After a turn of the queue: "Get in line again" on the card that says so. */
let afterTurn = '';
/** What the host does not let us do right now (P.RIGHT_*): the webcam stays off, the chat closed. */
let rightsNow = 0;

const TURN_SOON = new URL('../sounds/turn-soon.flac', import.meta.url);
const TURN_NOW = new URL('../sounds/turn-now.flac', import.meta.url);
const PAGE_TITLE = document.title;

/** Gets in line in a streamer's queue and shows the card that waits. */
function openQueue(id, linkName) {
  if (queueWait) queueWait.leave();
  queueId = id;
  queueLinkName = linkName || '';
  afterTurn = '';
  rememberQueue();
  const name = ($('join-name').value || recall('psrpt.name') || '').trim();
  queueWait = new QueueWait({ queue: id, name, kind: onPhoneOrTablet() ? 'phone' : 'browser',
    url: LOCAL_QUEUE || undefined, storage: window.sessionStorage }, {
    onChange: () => renderQueue(),
    onSound: (which) => {
      // A page may play sound only after a click; the title says it anyway
      new Audio(which === 'now' ? TURN_NOW : TURN_SOON).play().catch(() => {});
    },
    onCalled: (link, ticket) => queueCalled(link, ticket),
  });
  pad.read();
  queueWait.start(!!pad.kind);
  renderQueue();
  show(ui.queue);
}

/** What a reload opens again: the queue, by the link we came with. */
function rememberQueue() {
  try {
    sessionStorage.setItem('psrpt.invite', queueLinkName ? '#r=' + queueLinkName : '#q=' + queueId);
  } catch (e) {
    // only for this visit, then
  }
}

/** Whether we are in the line of the queue `id` already, or in our turn from it: the place stays, and its card is there. */
function stillInLine(id) {
  if (!queueWait || queueId !== id || queueWait.stopped || afterTurn) return false;
  rememberQueue();
  renderQueue();
  show(ui.queue);
  return true;
}

/** Our turn: into the room with the invite and the ticket, at once. False while another room is being joined: said again then, should that not work. */
function queueCalled(link, ticket) {
  // A link opened meanwhile is still looked up: the turn goes first. Not before a room that is being joined
  if (joining && joining.lookup) cancelJoin();
  if (joining) return false;
  let text = link;
  if (LOCAL_MEET && !text.includes('?meet=')) text += '?meet=' + LOCAL_MEET;
  const parsed = parseInvite(text, LOCAL);
  if (!parsed) {
    renderQueue('The queue sent an invite this page does not know. The app may be newer than this page.');
    return true;
  }
  invite = parsed;
  invite.text = queueLinkName ? `#r=${queueLinkName}` : `#q=${queueId}`;
  invite.turn = true;
  rememberQueue(); // the link of another room may have been opened since
  queueTicket = ticket;
  join();
  return true;
}

/** Out of the line (or a turn that is over forgotten). */
function endQueue() {
  if (queueWait) queueWait.leave();
  queueWait = null;
  queueId = '';
  afterTurn = '';
  document.title = PAGE_TITLE;
}

function leaveQueue() {
  endQueue();
  try {
    sessionStorage.removeItem('psrpt.invite');
  } catch (e) {
    // nothing kept
  }
  show(ui.landing);
}

/** The card while we wait: the code to type in the streamer's chat, our place, who plays and who is next. */
function renderQueue(problem = '') {
  if (!queueWait) return;
  const q = queueWait.state;
  const host = q.host || 'the streamer';
  const over = QUEUE_OVER.includes(q.state);
  // Our turn goes on without us in the room, say after a reload: back in with what the queue called us with
  const back = (q.state === 'called' || q.state === 'playing') && !session && !joining ? queueWait.turn : null;
  queueWait.setReady(!!pad.kind);
  const card = ui.queue;
  card.textContent = '';
  const who = el('div', 'invite-who');
  const face = el('div', 'invite-face door');
  face.append(DOOR_ICON.cloneNode(true));
  const head = el('div', 'head-text');
  const kicker = el('p', 'invite-kicker', q.channel ? `${host} · live on Twitch` : host);
  const title = back ? "It's your turn"
    : q.state === 'called' ? 'Your turn: joining…'
    : q.state === 'next' ? "You're next"
    : q.state === 'playing' ? "You're playing"
    : q.state === 'missed' ? 'You missed your turn'
    : q.state === 'done' ? 'Your turn is over. Thanks for playing!'
    : q.state === 'removed' ? "You're no longer in line"
    : q.state === 'closed' ? 'Nobody new gets in line right now'
    : q.state === 'gone' ? 'This queue has ended'
    : q.state === 'full' ? 'The line is full'
    : q.place > 0 ? `You're number ${q.place} in ${host}'s line` : 'Getting in line…';
  head.append(kicker, el('h2', '', title));
  if (!over && q.seats) {
    head.append(el('p', 'head-sub', [q.title, `${q.seats === 1 ? '1 viewer plays' : `${q.seats} viewers play`} in each round`,
      `${q.count || 0} in line`].filter(Boolean).join(' · ')));
  }
  who.append(face, head);
  card.append(who);
  document.title = q.state === 'called' ? 'Your turn! · ControlTogether' : q.state === 'next' ? "You're next · ControlTogether" : PAGE_TITLE;

  if (!over) {
    // The code proves the name in the chat (Twitch, YouTube, TikTok): shown until the streamer's app heard it
    if (!back && !q.twitch && q.code && q.chat !== false) {
      const step = el('div', 'queue-step');
      step.append(el('p', 'queue-step-title', `Type this in ${host}'s chat`));
      const row = el('div', 'queue-code');
      const code = el('code', '', `!join ${q.code}`);
      const copy = el('button', 'primary', 'Copy');
      copy.type = 'button';
      copy.addEventListener('click', () => {
        navigator.clipboard.writeText(`!join ${q.code}`).then(() => {
          copy.textContent = 'Copied';
          setTimeout(() => (copy.textContent = 'Copy'), 1500);
        }).catch(() => {});
      });
      row.append(code, copy);
      step.append(row, el('p', 'queue-note', q.onlyTwitch
        ? 'Only viewers with a name from the chat get a turn here. The code shows the queue which name is yours, so nobody can take your place.'
        : `The code shows the queue which name in the chat is yours, so nobody can take your place. Without it you wait as "${q.name || 'Viewer'}".`));
      card.append(step);
    } else if (q.twitch) {
      const proven = el('p', 'queue-note', `In line as ${q.name}, proven in the chat.`);
      if (q.newCode) {
        const other = el('button', 'queue-new-code', 'Not you? Get a new code');
        other.type = 'button';
        other.addEventListener('click', () => queueWait && queueWait.askNewCode());
        proven.append(' ', other);
      }
      card.append(proven);
    }
    if ((q.playing || []).length || (q.next || []).length) {
      card.append(el('p', 'queue-line', `Playing: ${(q.playing || []).join(', ') || '–'}   ·   Next: ${(q.next || []).join(', ') || '–'}`));
    }
    const r = q.rights || {};
    card.append(el('p', 'queue-note', `While you play: microphone ${r.microphone ? 'on' : 'off'}, webcam ${r.camera ? 'on' : 'off'}, chat ${r.chat ? 'on' : 'off'}.`
      + (back ? ' Join again brings you back in for the rest of your turn.'
        : ' Keep this page open: you hear a sound when you are next, and it joins by itself when it is your turn.')));
  }
  if (problem || q.error) card.append(el('p', 'problem', problem || q.error));
  const slot = el('div', 'you-slot');
  slot.id = 'you-in-queue';
  card.append(slot);
  const foot = el('div', 'queue-foot');
  const leave = el('button', over ? '' : 'leave', over ? 'OK' : 'Leave the line');
  leave.type = 'button';
  leave.addEventListener('click', leaveQueue);
  foot.append(leave);
  if (back) {
    const again = el('button', 'primary', 'Join again');
    again.type = 'button';
    again.addEventListener('click', () => queueCalled(back.invite, back.ticket));
    foot.append(again);
  }
  card.append(foot);
  placeYou();
}

/** What the host lets us do changed: the webcam off if it may not be seen, the chat closed if it may not be read. */
function applyRights(rights) {
  if (rights === rightsNow) return;
  const before = rightsNow;
  rightsNow = rights;
  if ((rights & P.RIGHT_NO_CAMERA) && (camera.on || camera.starting)) {
    stopCamera();
    notice('The host has turned your webcam off.');
  }
  const noChat = (rights & P.RIGHT_NO_CHAT) !== 0;
  if (noChat !== ((before & P.RIGHT_NO_CHAT) !== 0)) {
    roomInput.setEnabled(!noChat, noChat ? 'The host has turned the chat off for you' : 'Message everybody…');
    if (session) notice(noChat ? 'The host has turned the chat off for you.' : 'You can write in the chat again.');
  }
  syncVoice();
}

/**
 * A supporter's room link: where it leads right now, then joined as that invite. Pasted (`now`),
 * it joins at once, as the app's Join does; opened as the page's address, it shows the invite with
 * Join, because a browser lets a page start its sound only from a click. While it is looked up,
 * the front page says so with Cancel, as while joining.
 */
async function openRoomLink(name, now = false) {
  if (joining) return;
  try {
    // A reload looks it up again: the invite behind it may have changed
    sessionStorage.setItem('psrpt.invite', '#r=' + name);
  } catch (e) {
    // only for this visit, then
  }
  if (ui.landing.hidden && ui.join.hidden) show(ui.landing);
  frontError('');
  const seq = ++joinSeq;
  joining = { seq, from: 'invite', room: '', key: '', title: '', waiting: false, lookup: name };
  showJoining();
  focusJoinCancel();
  const r = LOCAL_LINKS ? await resolveRoomLink(name, LOCAL_LINKS) : await resolveRoomLink(name);
  if (seq !== joinSeq) return; // cancelled meanwhile
  joining = null;
  showJoining();
  // Its streamer's viewer queue is on: in line first, the room with a ticket when it is our turn
  if (r.ok && r.queue) {
    if (!stillInLine(r.queue)) openQueue(r.queue, name);
    return;
  }
  if (!r.ok || !r.live) {
    // It leads nowhere: still in the line we are in
    if (stillInLine(queueId)) {
      info('Room link', r.error);
      return;
    }
    frontError(r.error);
    // The way on: the same link in the field, so that Join tries again; or a room of the list
    if (!ui.landing.hidden) $('landing-invite').value = `${location.origin}${location.pathname.replace(/[^/]*$/, '')}r/${name}`;
    return;
  }
  let text = r.web || r.invite;
  if (LOCAL_MEET && !text.includes('?meet=')) text += '?meet=' + LOCAL_MEET;
  const parsed = parseInvite(text, LOCAL);
  if (!parsed) {
    frontError('The room link leads to an invite this page does not know. The app may be newer than this page.');
    return;
  }
  invite = parsed;
  invite.text = text;
  invite.roomLink = name;
  if (now) join();
  else showJoin();
}

/**
 * A room code (docs/room-codes.md): what the list of rooms says it stands for, then joined as that
 * invite, at once, as the app's Join does. While it is looked up, the front page says so with Cancel.
 * @param {string} digits twelve digits
 */
async function openRoomCode(digits) {
  if (joining) return;
  if (ui.landing.hidden && ui.join.hidden) show(ui.landing);
  frontError('');
  const seq = ++joinSeq;
  const shown = `${digits.slice(0, 4)} ${digits.slice(4, 8)} ${digits.slice(8)}`;
  joining = { seq, from: 'invite', room: '', key: '', title: '', waiting: false, lookup: shown, code: shown };
  showJoining();
  focusJoinCancel();
  const r = await resolveRoomCode(digits, ROOMS_URL);
  if (seq !== joinSeq) return; // cancelled meanwhile
  joining = null;
  showJoining();
  if (!r.ok) {
    frontError(r.error);
    // The way on: the same code in the field, so that Join tries again
    if (!ui.landing.hidden) $('landing-invite').value = shown;
    return;
  }
  let text = r.web || r.invite;
  if (LOCAL_MEET && !text.includes('?meet=')) text += '?meet=' + LOCAL_MEET;
  const parsed = parseInvite(text, LOCAL);
  if (!parsed) {
    frontError('The room code leads to an invite this page does not know. The app may be newer than this page.');
    return;
  }
  try {
    // A reload joins the same session again, without asking the list once more
    sessionStorage.setItem('psrpt.invite', text);
  } catch (e) {
    // only for this visit, then
  }
  invite = parsed;
  invite.text = text;
  join();
}

/** A link that is no invite (cut short, say): said at the field for a link, with the way on. */
function showBroken() {
  try {
    sessionStorage.removeItem('psrpt.invite');
  } catch (e) {
    // nothing kept, then
  }
  show(ui.landing);
  frontError('That link is not complete: part of it is missing. Ask your friend to send it again, or copy the whole link and paste it here. You can also join one of the public rooms below.');
  $('landing-invite').focus({ preventScroll: true });
}

/** Why joining did not work, under the invite or the field for one, as the app shows it ('' takes it away). */
function frontError(text) {
  const where = !ui.join.hidden ? $('join-error') : $('landing-error');
  for (const p of [$('join-error'), $('landing-error')]) {
    p.hidden = p !== where || !text;
    if (p === where) p.textContent = text;
  }
}

// ------------------------------------------------------------------ the player's picture

async function setAvatar(data, store) {
  if (!data || !data.length || data.length > P.MAX_AVATAR_SIZE) {
    avatar = null;
    if (store) forget('psrpt.avatar');
  } else {
    // A picture goes by the first bytes of its SHA-256, as everywhere in the protocol
    const digest = new Uint8Array(await crypto.subtle.digest('SHA-256', data));
    avatar = { ref: { hash: digest.slice(0, 8), size: data.length, valid: true }, data };
    if (store) remember('psrpt.avatar', base64UrlEncode(data));
  }
  showAvatar();
  friendsProfile();
}

function showAvatar() {
  const b = $('join-avatar');
  const old = b.dataset.url;
  if (old) URL.revokeObjectURL(old);
  if (avatar) {
    const url = URL.createObjectURL(new Blob([avatar.data], { type: 'image/jpeg' }));
    b.dataset.url = url;
    b.style.backgroundImage = `url("${url}")`;
    b.textContent = '';
  } else {
    b.dataset.url = '';
    b.style.backgroundImage = '';
    b.textContent = ($('join-name').value.trim()[0] || '+').toUpperCase();
  }
  $('join-avatar-remove').hidden = !avatar;
}

// ------------------------------------------------------------------ before joining

/** The invite's key, which tells sessions apart; '' without an invite. */
function inviteKey() {
  return invite && invite.secret ? base64UrlEncode(invite.secret) : '';
}

/**
 * The room an invite is for: the one it was joined from (the list, a friend's card), or the one
 * on the list of public rooms with the same key (a room's link, or an invite of a listed room).
 */
function headRoom() {
  if (!invite) return null;
  return invite.room || roomOfInvite(roomList, invite.text || '', LOCAL);
}

/** Who invites, as far as the page knows: the name the host's app put in the link, or the one it gave when joined before. */
function inviteHost() {
  const before = invite.recent;
  const name = cleanName(invite.hostName || (before && before.host) || '');
  return { name, console: invite.console || (before && before.console) || '' };
}

/** How many play in a room, and how many places are free: "3 of 4 · 1 place free". */
function placesLine(room) {
  const free = Math.max(0, room.max - room.players);
  return `${room.players} of ${room.max} · ${room.full || !free ? 'full' : free === 1 ? '1 place free' : `${free} places free`}`;
}

let inviteDrawn = '';
/**
 * The invite's card: a room shows its game's picture, its title, host, language and console,
 * who plays and its badges (as its card on the list); a friend's invite who invites ("Crypto90
 * invites you to play", from the link or from when it was joined before) with "Open now" and
 * the console, or "You are invited to play" while nothing is known. Join says whom it joins.
 * Every name is untrusted text: only ever textContent.
 */
function fillInvite() {
  if (!invite) return;
  const room = headRoom();
  const before = !room ? invite.recent : null;
  const host = inviteHost();
  const status = recentStatus.has(inviteKey()) ? recentStatus.get(inviteKey()) : UNKNOWN;
  const drawn = JSON.stringify([room, before, host, status, inviteKey()]);
  if (drawn === inviteDrawn) return;
  inviteDrawn = drawn;
  const placedRoom = ui.front.classList.contains('view-room');
  if (!!room !== placedRoom && !ui.join.hidden) placeYou();

  const cover = $('join-cover');
  cover.replaceChildren(...(room ? [roomCover(room)] : []));
  cover.hidden = !room;
  const face = $('join-tile');
  face.hidden = !!room;
  face.classList.toggle('door', !host.name);
  if (host.name) face.textContent = initialOf(host.name);
  else if (!face.querySelector('svg')) face.replaceChildren(DOOR_ICON.cloneNode(true));

  const kicker = $('join-kicker');
  kicker.hidden = !!room || !host.name;
  const title = $('join-title');
  title.textContent = room ? room.title : host.name || 'You are invited to play';
  if (room && room.supporter) {
    // Its host supports the project: the heart of its card on the list
    const heart = el('span', 'room-heart', '♥');
    heart.title = 'Hosted by a supporter of the project';
    heart.setAttribute('role', 'img');
    heart.setAttribute('aria-label', 'Hosted by a supporter of the project');
    title.append(' ', heart);
  }

  // A room: who hosts, in what language, on what; joined before: what it was, and when
  const sub = $('join-sub');
  if (room) {
    const line = [room.host, room.lang !== undefined ? languageName(room.lang) : '', consoleName(room.console)].filter(Boolean).join(' · ');
    sub.replaceChildren(el('span', 'host-face', initialOf(room.host)), el('span', '', line));
    sub.firstChild.setAttribute('aria-hidden', 'true');
  } else if (before) {
    const what = [before.title && before.title !== `${before.host}'s session` ? before.title : '', before.game ? `plays ${before.game}` : ''];
    sub.replaceChildren(el('span', '', [...what.filter(Boolean), joinedText(before.joined)].join(' · ')));
  } else sub.replaceChildren();
  sub.hidden = !sub.textContent;

  // Who plays in a room, and the places still free
  const players = $('join-players');
  players.replaceChildren();
  if (room && room.max > 0) {
    const faces = room.initials.length ? roomFaces(room) : el('span', 'faces');
    const free = Math.min(3, Math.max(0, room.max - room.players));
    for (let i = 0; i < free; i++) faces.append(el('span', 'face free'));
    faces.setAttribute('aria-hidden', 'true');
    players.append(faces, el('span', '', placesLine(room)));
  }
  players.hidden = !players.childElementCount;

  // Open now, how it is played and how one gets in; for a friend's invite: open now, and on what
  const badges = $('join-badges');
  badges.replaceChildren();
  const open = room ? OPEN : status;
  if (open !== UNKNOWN) {
    const tone = open === OPEN ? ' good' : open === LOOKING ? ' wait' : '';
    badges.append(el('span', 'badge dot' + tone, open === OPEN ? 'Open now' : open === LOOKING ? 'Checking…' : 'Not open right now'));
  }
  if (room) {
    if (CONTROL[room.control]) badges.append(badge('badge play', CONTROL[room.control]));
    if (POLICY[room.policy]) badges.append(room.talk && room.policy !== 'ask' ? el('span', 'badge door', 'Join and talk') : badge('badge door', POLICY[room.policy]));
    if (room.twitch && room.twitch.length) {
      const live = el('span', 'badge twitch', room.twitch.length > 1 ? `${room.twitch.length} on Twitch` : 'On Twitch');
      live.prepend(el('i'));
      badges.append(live);
    }
    if (room.web === false) badges.append(el('span', 'badge', 'App only'));
  } else if (host.console) badges.append(el('span', 'badge system', consoleName(host.console)));
  badges.hidden = !badges.childElementCount;

  // What happens, and what to do while the host is not there
  const name = room ? room.host : host.name;
  $('join-what').textContent = open === CLOSED
    ? `${name || 'The host'} is not sharing right now. Join once they have started: this page checks every few seconds, and says “Open now” then.`
    : room ? '' : name ? `You see and hear ${name}’s game, and your controller plays along in it. Nothing to install.`
      : 'You see and hear your friend’s game, and your controller plays along in it. Nothing to install.';
  $('join-what').hidden = !$('join-what').textContent;
  syncJoinButton();
  syncAppLink();
}

/** Join, saying whom it joins, and the line under it: how one gets in. */
function syncJoinButton() {
  if (!invite) return;
  const room = headRoom();
  const host = inviteHost();
  const byInvite = !!joining && joining.from === 'invite';
  $('join-button-text').textContent = byInvite ? (joining.waiting ? 'Knocking…' : 'Connecting…')
    : room ? 'Join the room' : host.name ? `Join ${host.name}` : 'Join';
  $('join-button').setAttribute('aria-label', byInvite ? $('join-button-text').textContent
    : room ? `Join the room “${room.title}”` : host.name ? `Join ${host.name}` : 'Join');
  const policy = room && POLICY[room.policy] ? POLICY[room.policy][1] : '';
  // A room this page cannot join, as its card on the list says: Join rests
  const blocked = !!room && (room.web === false || room.compatible === false);
  $('join-button').disabled = !!joining || blocked;
  $('join-dock-sub').textContent = room && room.web === false ? 'App only: this room takes players of the app, not browsers.'
    : room && room.compatible === false ? 'Needs another version of the app: the host has to update before browsers can join.'
      : room && room.full ? 'Full right now: Join works again once a place is free.'
        : policy || 'Some hosts let you in after a knock.';
}

/**
 * An invite from a link, ready to join: what it is, who joins, and Join. `error` is why the
 * last try did not work, shown right over Join, as the app shows it under the invite.
 */
function showJoin(error = '') {
  if (!invite) {
    show(ui.landing);
    return;
  }
  if (!invite.room && !invite.recent) invite.recent = recent.find((e) => e.key === inviteKey()) || null;
  inviteDrawn = '';
  const fresh = ui.join.hidden;
  if (fresh) roomsBrowsed = false;
  const problem = $('join-error');
  problem.textContent = error;
  problem.hidden = !error;
  show(ui.join);
  lookRecent();
  fillInvite();
  placeYou();
  // Keys and a controller start at Join; a finger gets no ring around it (a controller's first
  // press brings the focus to Join all the same, navStart)
  if (!matchMedia('(pointer: coarse)').matches) $('join-button').focus({ preventScroll: true });
  else if (ui.front.contains(document.activeElement)) document.activeElement.blur();
  if (error) problem.scrollIntoView({ block: 'nearest' });
  // Back from a long session: the card after it, a moment later (maybeShowSupport says whether)
  if (supportPending) setTimeout(maybeShowSupport, 800);
}

/** "You join as": the name, the picture, controller only, and what this browser cannot do. */
function fillYou() {
  $('join-name').value = recall('psrpt.name');
  $('join-controller-only').checked = recall('psrpt.controllerOnly') === '1';
  const warning = $('join-warning');
  const problems = [];
  if (typeof RTCPeerConnection !== 'function') {
    problems.push('This browser has no WebRTC, which the connection to the host needs. A current Chrome, Edge, Firefox or Safari has it.');
  } else if (!VideoPlayer.supported()) {
    problems.push('This browser cannot show the picture (it lacks WebCodecs). You can still join with your controller only, for example when you sit in front of the same TV. For picture and sound use a current Chrome, Edge, Firefox or Safari.');
  } else if (!Sound.supported()) {
    problems.push('This browser can show the picture but not play the sound. A current Chrome, Edge, Firefox or Safari can do both.');
  }
  if (!window.isSecureContext) {
    problems.push('This page was not opened over HTTPS, so the browser keeps controllers and the microphone from it.');
  }
  warning.hidden = problems.length === 0;
  warning.textContent = problems.join(' ');
  showOwnPad();
  showAvatar();
  syncNoName();
  syncQuick();
}

/** Voice and Webcam under "You join as": the same settings as in the window Voice & webcam. */
function syncQuick() {
  const voice = $('join-voice');
  voice.checked = recall('psrpt.voice') === '1' && Sound.supported();
  voice.disabled = !Sound.supported();
  voice.closest('label').title = Sound.supported() ? '' : 'This browser cannot play sound, so there is no voice chat here.';
  const cam = $('join-webcam');
  const on = prefs.camOn && Camera.supported();
  cam.setAttribute('aria-pressed', String(on));
  cam.disabled = !Camera.supported();
  $('join-webcam-text').textContent = on ? 'Webcam on' : 'Webcam off';
}

function syncNoName() {
  $('join-noname').hidden = $('join-name').value.trim().length > 0;
}

// ------------------------------------------------------------------ joining

/** Whether this browser shows the console's picture in this session. */
function hasPicture() {
  return !controllerOnly && VideoPlayer.supported();
}

/** What the host is asked to send. */
function wantFlags() {
  // The others' webcams, unless this player does not want to see them (Voice & webcam)
  let want = prefs.showCams ? P.WANT_CAMS : 0;
  // Controller only: no picture and no sound, but still rumble, voices and webcams, as in the app
  if (hasPicture()) {
    want |= P.WANT_VIDEO;
    if (Sound.supported()) want |= P.WANT_AUDIO;
  }
  if (voiceOn && Sound.supported()) want |= P.WANT_VOICE;
  // The game's haptics, as rumble, unless Rumble strength is off
  if (rumbleScale(cprefs.rumble) > 0) want |= P.WANT_HAPTICS;
  // A guest only gets the others' inputs when it asks for them
  // Everybody's buttons: for the controllers on the picture, and for the evening's moments while
  // they are being noted (gamenight.js counts each player's presses)
  // And for clips, which show everybody's controller (clip/clips.js)
  if ((hud && hud.wantPads) || gameNight.running || clips.on) want |= P.WANT_INPUTS;
  if (wantsMusic()) want |= P.WANT_MUSIC;
  return want;
}

/**
 * The room's music: asked for while the host shares it and this player hears it (it is not muted
 * and has a volume), so that nobody gets the traffic for music they do not listen to. Apart from
 * the picture, like the voices: Just talk has it too, and so does Controller only.
 */
function wantsMusic() {
  return P.hostSharesMusic(session ? session.state : null) && Sound.supported() && !!sound.mixer
    && prefs.musicVolume > 0 && !prefs.musicMuted;
}

function mediaFlags() {
  let media = camera.on ? P.MEDIA_CAMERA : 0;
  if (voiceOn) media |= P.MEDIA_VOICE | (micMuted || !sound.micOn ? P.MEDIA_MUTED : 0);
  // Players who go live from the app leave us out of their streams
  if (prefs.noStreams) media |= P.MEDIA_NO_STREAMS;
  return media;
}

function applyWant() {
  if (session) session.setWant(wantFlags());
}

/**
 * The menu's "Disconnect controller": in a session, while there is something to disconnect (a
 * controller, the keyboard as one, the controls on the screen) or it is off, as in the app.
 */
function syncControllerOff() {
  const something = !!pad && (!!pad.kind || pad.keyboardOn || !!(touch && touch.visible));
  const shown = !!session && (something || controllerOff);
  const now = `${shown}:${controllerOff}`;
  if (!menu || now === controllerOffShown) return;
  controllerOffShown = now;
  menu.setControllerOff(shown, controllerOff);
}

/**
 * The controller as the others see it: none while it is disconnected in the menu; else what is held,
 * drawn as the Controller shape the session started with, as the app does (padshapes.js shownKind()).
 */
function shownController(s) {
  if (controllerOff) s.setController(P.CONTROLLER_NONE, P.BATTERY_UNKNOWN);
  else s.setController(shownKind(pad.shownKind, sessionShape), pad.battery);
}

function makeSession(again = false) {
  // Controller shape (Controller skins…): for this session, as the look is
  sessionShape = skins.shape;
  // Called by a streamer's viewer queue: its ticket, for this join and for coming back during this turn (rejoin())
  const ticket = again ? turnTicket : queueTicket;
  turnTicket = ticket;
  queueTicket = '';
  const s = new Session({
    ticket,
    secret: invite.secret,
    meetUrl: invite.meetUrl,
    stun: invite.stun,
    // Nameless, the host calls the player "Guest 2" and so on, as it does for the app
    name: $('join-name').value.trim(),
    playerId: playerId(),
    avatar,
    // How our controller looks to everybody, and that we support the project (the host shows the heart):
    // the looks server's proof, signed for the Hello; the key itself never goes to a host
    look: ownLook.kind ? ownLook : null,
    supporterSign: async (nonce) => {
      await skins.refresh();
      if (!skins.supporter) return null;
      // A proof missing or older than 6 hours: asked for now, a few seconds at most
      await Promise.race([supporterProof.refresh(skins.supporterKey).catch(() => false), new Promise((r) => setTimeout(r, 3000))]);
      const signed = await supporterProof.forHello(nonce);
      emoteSupporter = !!signed;
      // a supporter has every released pack: their files name them (emotepacks.js)
      if (emoteSupporter) wantReleasedPacks();
      return signed;
    },
    // The entrance we arrive in (Controller skins…): a supporter's, which their proof above covers
    wears: () => {
      const entrance = skinsDialog ? skinsDialog.entrance : '';
      return entrance ? [`entrance:${entrance}`] : [];
    },
    want: wantFlags(),
    // The picture it asks for: the host decides (Auto), its console's own, or a smaller one it makes
    picture: prefs.picture,
  }, {
    onStatus: connectingStatus,
    onState,
    onVideoConfig: (config) => {
      if (player) player.setConfig(config);
      clips.videoConfig(config);
    },
    onPicture: () => syncHostPicture(),
    onVideoFrame: (frame) => {
      if (player) player.push(frame);
      clips.video(frame);
    },
    // Somebody else saved a clip: everybody knows
    onClip: (c) => {
      const who = lastState && lastState.participants.find((p) => p.slot === c.slot);
      hud.toast(`${who && who.name ? who.name : 'Somebody'} saved a clip of the last ${clipWords(c.seconds)}`, true);
    },
    onAudio: (opus) => sound.pushGame(opus),
    onVoice: (slot, opus) => sound.pushVoice(slot, opus),
    onMusic: (opus) => sound.pushMusic(opus),
    onMusicNow: (m) => {
      m.at = performance.now();
      // Our own music: somebody else's took over, or the host switched music from guests off
      if (ownMusic && ownMusic.on) {
        const mine = !!m.dj && !!session.welcome && m.dj === session.welcome.slot;
        if (mine) ownConfirmed = true;
        else if (!m.guestsPlay || ownConfirmed) {
          ownMusic.stop();
          notice(!m.guestsPlay ? 'The host stopped music from guests.' : 'Somebody else plays music to the room now.');
        }
      }
      musicNow = m;
      showMusicNow();
      syncMusic();
    },
    onHaptics: (pcm) => {
      if (pad) pad.haptics(pcm);
    },
    onInputs,
    onChat,
    onChatFailed: chatFailed,
    onChatMarks,
    onEmote,
    onBlob,
    onCamFragment,
    onClosed,
    // A host that lets its friends control its computer asks whether we are one: our friends answer
    onFriendAsk: (ask, helloNonce) => (friends ? friends.answerFriendAsk(ask, helloNonce) : null),
    onNewKey: (secret) => {
      if (s === session) takeNewKey(secret);
    },
  });
  s.setMedia(mediaFlags());
  if (pad) {
    pad.read();
    shownController(s);
  }
  return s;
}

/**
 * The host made a new invite and handed its key to whoever is in: the one we came with leads in no
 * more. Getting back after a loss, Join again, a reload and the sessions joined before go by the new one.
 */
function takeNewKey(secret) {
  const before = inviteKey();
  if (!before) return;
  invite.secret = secret;
  // Not what leads there by itself: a room link, a queue
  if (keyOf(invite.text || '', LOCAL) === before) invite.text = withNewKey(invite.text, secret, LOCAL);
  try {
    const kept = sessionStorage.getItem('psrpt.invite') || '';
    if (keyOf(kept, LOCAL) === before) sessionStorage.setItem('psrpt.invite', withNewKey(kept, secret, LOCAL));
  } catch (e) {
    // only for this visit, then
  }
  recent = replaceKey(recent, before, secret, LOCAL);
  recentStatus.delete(before);
  recentStatus.set(inviteKey(), OPEN);
  saveRecent();
}

/** What happens on the way in: looking for the host, or waiting at its door, as the app says it. */
function connectingStatus(text) {
  if (!joining) return;
  const waiting = text === 'Waiting for the host to let you in…';
  if (waiting === joining.waiting) return;
  joining.waiting = waiting;
  showJoining();
}

/** The front page as it is while joining, or no longer: the cards of the rooms and recent sessions, and the strip under the invite. */
function showJoining() {
  renderRooms();
  renderRecent();
  showInviteWait();
  // The invite's Join rests while joining, and says "Connecting…" while it is the one joining, as in the app
  const byInvite = !!joining && joining.from === 'invite';
  const paste = $('landing-form').querySelector('button[type="submit"]');
  paste.disabled = !!joining;
  paste.textContent = byInvite && !joining.lookup && !ui.landing.hidden ? 'Connecting…' : 'Join';
  syncJoinButton();
}

/**
 * Joined with an invite (a link, a recent session, or a room that is not in the list right now):
 * what happens and a way out, under the invite, as the app's Join page has it.
 */
let inviteWait = null;
function showInviteWait() {
  const wanted = !!joining && !roomsDrawn.joiningShown;
  const host = invite && !ui.join.hidden ? (headRoom() ? headRoom().host : inviteHost().name) : '';
  const title = !joining ? '' : joining.code ? `Looking up the room code ${joining.code}…` : joining.lookup ? `Looking up the room link “${joining.lookup}”…`
    : joining.mic ? 'Your browser asks for the microphone…'
    : !joining.waiting ? 'Looking for the host…'
      : host ? `Waiting for ${host} to let you in…`
        : joining.title ? `Waiting for the host of "${joining.title}" to let you in…` : 'Waiting for the host to let you in…';
  const line = !joining ? '' : joining.mic ? 'Allow it to talk with the others, or block it to only listen.'
    : joining.waiting ? `${host || 'The host'} sees your name. You can keep looking around meanwhile.` : '';
  const where = !ui.join.hidden ? ui.join : ui.landing;
  if (!wanted || !inviteWait || inviteWait.title !== title || inviteWait.where !== where) {
    const hadFocus = !!inviteWait && inviteWait.el.contains(document.activeElement);
    if (inviteWait) inviteWait.el.remove();
    inviteWait = null;
    if (!wanted) {
      syncDocked();
      return;
    }
    inviteWait = { ...waitStrip(title, line), title, where };
    inviteWait.el.classList.add('invite-wait');
    // Right over the invite's Join (at the foot of a phone's screen), or under the field for a link
    if (where === ui.join) $('join-button').before(inviteWait.el);
    else $('landing-form').after(inviteWait.el);
    if (hadFocus) inviteWait.cancel.focus();
    syncDocked();
  }
}

/** The way out of a join under way gets the focus: on the room's card, or under the invite. */
function focusJoinCancel() {
  const strip = roomsDrawn.joiningShown ? $('rooms-list').querySelector('.join-cancel') : inviteWait && inviteWait.cancel;
  if (strip) strip.focus();
}

/**
 * Cancel while joining, also while the browser still asks for the microphone: the join stops
 * where it is, and the front page is as it was.
 */
function cancelJoin() {
  if (!joining) return;
  const hadFocus = document.activeElement && document.activeElement.classList.contains('join-cancel');
  const lookup = !!joining.lookup;
  joinSeq++;
  joining = null;
  const s = session;
  session = null;
  syncControllerOff();
  if (s) s.close();
  sound.stopMic();
  showJoining();
  // A link was looked up while we wait in a line: back to its card
  if (lookup && stillInLine(queueId)) return;
  if (hadFocus) $(ui.join.hidden ? 'landing-invite' : 'join-button').focus();
}

/** The microphone, for a player who is in the voice chat. */
async function openMic() {
  // Left again while the sound was starting
  if (!voiceOn) return;
  const starting = sound.startMic();
  syncVoice();
  const problem = await starting;
  if (problem) notice(`Voice chat: ${problem} You can listen but not talk.`);
  sound.setMicMuted(micMuted);
}

/**
 * Joins the invite. The front page stays meanwhile, with the rooms and the recent sessions, as on
 * the app's Join page: the room's card, the recent session's Join or a strip under the invite says
 * how far it is, with Cancel. `from` says where Join was pressed: {from: 'room', room: its
 * invite, title}, {from: 'recent', key, title}, or nothing for the invite itself.
 */
async function join(from = {}) {
  // One at a time, as in the app
  if (joining) return;
  if (!invite) {
    // Nothing to join with: back to where a link can be pasted
    show(ui.landing);
    return;
  }
  if (typeof RTCPeerConnection !== 'function') {
    showJoin('This browser has no WebRTC, which the connection to the host needs. A current Chrome, Edge, Firefox or Safari has it.');
    return;
  }
  // A new session starts with the controller connected, as in the app; getting the same one back
  // after a dropped connection (rejoin) keeps it as it was, as the app's session does
  controllerOff = false;
  remember('psrpt.name', $('join-name').value.trim());
  controllerOnly = $('join-controller-only').checked;
  // Voice & webcam says whether to take part and how to start, as the app's settings
  voiceOn = recall('psrpt.voice') === '1' && Sound.supported();
  micMuted = voiceOn && recall('psrpt.muted') === '1';
  remember('psrpt.controllerOnly', controllerOnly ? '1' : '0');
  leaving = false;
  reconnecting = '';
  // From a card of a session that has ended: back to the invite, where it says how far it is
  if (ui.landing.hidden && ui.join.hidden) showJoin();
  const seq = ++joinSeq;
  joining = { seq, from: from.from || 'invite', room: from.room || '', key: from.key || '', title: from.title || '', waiting: false };
  frontError('');
  showJoining();
  // The Join button rests: the keys go on to the way out, as in the app
  focusJoinCancel();

  // Now, while this is still the click on "Join": browsers start sound only then
  const soundOk = await sound.start();
  if (seq !== joinSeq) return; // cancelled meanwhile
  if (voiceOn && soundOk) {
    // The browser asks for the microphone: said where Join was, as long as it asks
    joining.mic = true;
    showJoining();
    await openMic();
    if (joining && joining.seq === seq) {
      joining.mic = false;
      showJoining();
    }
  } else if (voiceOn) voiceOn = false;
  // Cancelled while the browser asked for the microphone, which cancelJoin() has stopped
  if (seq !== joinSeq) return;

  // Our turn from a queue lets us in as often as it takes, not only at the first try
  if (invite.turn && !queueTicket && !afterTurn && queueWait && !queueWait.stopped && queueWait.turn) queueTicket = queueWait.turn.ticket;
  session = makeSession();
  const mine = session;
  try {
    await mine.connect();
  } catch (e) {
    if (mine !== session) return; // cancelled, or another attempt has taken over
    session = null;
    joining = null;
    syncControllerOff();
    sound.stopMic();
    // As in the app: why, under the invite; Join again is the way to try again
    showJoining();
    // Nobody there at all: the link may be an old one, replaced by a new invite since
    const more = e instanceof JoinError && e.kind === 'no-host' ? ' If they have made a new invite since, ask them for the new link.' : '';
    if (!(e instanceof JoinError && e.kind === 'cancelled')) showJoin((e && e.message ? e.message : String(e)) + more);
    return;
  }
  if (mine !== session) {
    mine.close();
    return;
  }
  joining = null;
  // In another room than our turn's: out of the line, as in the apps
  if (queueWait && !invite.turn) endQueue();
  // For the list of sessions joined before: who hosted it, and on what; a public room's title and
  // game also when it was joined with its invite rather than from the list, as the app does
  if (invite.text) {
    recent = addJoined(recent, invite.text, mine.welcome.hostName, consoleOf(mine.welcome.stream),
      invite.room || roomOfInvite(roomList, invite.text, LOCAL), Date.now(), LOCAL);
    if (recent.length) recentStatus.set(recent[0].key, OPEN);
    saveRecent();
  }
  // Each session starts with the D-pad as the D-pad, as in the app
  if (pad.dpadTouch) pad.dpadTouch.reset();
  padKeys.settle();
  enterStage(true);
  if (hasPicture() && !soundOk && sound.problem) notice(sound.problem);
  // Voice & webcam: "On when a session starts"
  if (prefs.camOn && Camera.supported() && !camera.on) startCamera();
}

/** `fresh`: a new join, whose first picture the connecting screen waits for; not getting one back. */
function enterStage(fresh = false) {
  if (fresh) {
    hideClipNote();
    clips.begin();
    supportTally.start();
    gameNight.start();
    applyWant();
    nightPresses.clear();
    nightButtons.clear();
    nightEmotes.length = 0;
    nightPending = null;
    document.querySelector('.game-night-note')?.remove();
  }
  ui.front.hidden = true;
  ui.stage.hidden = false;
  connectFailure = null;
  connectPeer = { host: session.welcome.hostName || '', stream: session.welcome.stream };
  if (fresh) pictureSeen = false;
  ui.banner.hidden = true;
  reconnecting = '';
  lastState = null;
  musicShared = false;
  musicNow = null;
  menu.setMusicNow(null, false);
  playersKey = '';
  lobbyOn = true;
  turnNotes = new TurnNotes();
  feedback = { rumble: 0, trigger: 0, led: 0, player: 0 };
  statsLast = { at: performance.now(), bytes: 0, shown: 0, fragments: 0, nacks: 0 };
  restartsSeen = { count: 0, times: [], told: false };
  weakNote = new WeakNote();
  showWeak(false);

  makePlayer();
  sound.setGameFormat(session.welcome.audio);
  // Every sound as it is heard here, for clips; the room's music is not in them
  sound.onSamples = (slot, planes) => {
    if (slot < 0) clips.sound(CLIP_GAME, planes);
    else if (!sound.deafened && !sound.muted.has(slot)) clips.sound(CLIP_VOICE + slot, planes);
  };
  sound.onVoiceFrame = (opus) => {
    if (session && voiceOn) session.sendVoice(opus);
  };
  camera.onFrame = (jpeg) => {
    if (session) session.sendCamFrame(jpeg);
    // What the others get of this player is what this player sees of themselves
    if (lastState) showCamFrame(lastState.yourSlot, jpeg);
  };
  showStageNote();
  // Friends see where this player is, as the app tells them of a guest
  if (friends) friends.setActivity(guestActivity((invite && invite.room && invite.room.game) || (invite && invite.recent && invite.recent.game)));

  syncMouseAim(true);
  clearInterval(padTimer);
  padTimer = setInterval(padTick, 4);
  clearInterval(slowTimer);
  slowTimer = setInterval(slowTick, 250);
  clearInterval(talkTimer);
  talkTimer = setInterval(updateTalking, 100);
  clearInterval(nightTimer);
  nightTimer = setInterval(sampleNight, 500);
  hud.layout();
  applyPicture();
  syncMenu();
  wake();
  if (navigator.wakeLock) {
    navigator.wakeLock.request('screen').then((lock) => {
      wakeLock = lock;
    }).catch(() => {});
  }
}

/** The picture's player, while this browser shows the picture. */
function makePlayer() {
  if (!hasPicture() || player || !session) return;
  player = new VideoPlayer(ui.screen, {
    onNeedKeyframe: () => {
      if (session) session.requestKeyframe();
    },
    onSize: () => applyPicture(),
    shownScale,
    // The first picture on the screen: the connecting screen fades into the game
    onShown: () => {
      if (pictureSeen) return;
      pictureSeen = true;
      syncConnect();
    },
    onError: (text) => {
      // It cannot play the console's own picture (H.265, or its decoder keeps failing): Auto takes the smaller one the host makes
      if (player && session && P.configStep(session.videoConfigId) === P.STEP_ORIGINAL) {
        const codec = player.codec === P.CODEC_H264 ? 'H.264' : 'H.265';
        session.setPicture(prefs.picture, true);
        if (session.picture && session.picture.offered) {
          if (prefs.picture !== P.PICTURE_ORIGINAL) {
            notice(player.unsupported ? `This browser cannot play the host's original picture (${codec}): you get the smaller one.`
              : 'This browser\'s video decoder keeps failing at the host\'s original picture: you get the smaller one.');
            return;
          }
          text += ' The smaller one may play: choose Auto or Smaller in the menu.';
        }
      }
      notice(text);
    },
  }, ui.screenSharp);
  player.setUpscale(prefs.quality === 'spatial');
  player.setCodec(session.welcome.stream.codec);
  clips.setCodec(session.welcome.stream.codec);
}

/** Picture and sound here, or the controller only: at joining, and any time after. */
function setPictureOn(on) {
  controllerOnly = !on;
  remember('psrpt.controllerOnly', controllerOnly ? '1' : '0');
  if (hasPicture()) {
    // The host sends the picture's setup and a key frame again once it is wanted
    if (!player) pictureSeen = false;
    makePlayer();
  } else if (player) {
    player.close();
    player = null;
  }
  applyWant();
  showStageNote();
  syncVoice();
  if (menu) syncPictureMenu();
  if (player) applyPicture();
}

/** Without the console's picture: the connecting screen says so, as the app's does. */
function showStageNote() {
  syncConnect();
}

/**
 * The connecting screen, as the app's stream view decides it: when it did not work; while the
 * host's console sleeps or is woken; with the controller only; from being let in to the first
 * picture, then a fade into the game. Not in Just talk, where no picture comes.
 */
function syncConnect() {
  if (!connect) return;
  const stream = session && session.welcome ? (lastState ? lastState.stream : session.welcome.stream) : connectPeer.stream;
  const own = lastState && session ? lastState.participants.find((p) => p.slot === lastState.yourSlot) : null;
  const phase = connectPhase({
    failed: !!connectFailure,
    stage: !ui.stage.hidden && !!session && !!stream,
    talk: isTalk(stream),
    asleep: !!stream && !!stream.asleep,
    waking: wakeAsked,
    switching: !!stream && !!stream.gcSwitching,
    picture: hasPicture(),
    pictureSeen,
  });
  const room = invite ? invite.room || roomOfInvite(roomList, invite.text || '', LOCAL) || invite.recent : null;
  connect.set(phase, connectView(phase, {
    host: connectPeer.host,
    game: room ? room.game || '' : '',
    title: room ? room.title || '' : '',
    cover: room ? room.cover || '' : '',
    stream: stream || connectPeer.stream,
    menuKeys: menuKeys(),
    mayWake: !!own && (own.flags & P.PARTICIPANT_MAY_WAKE) !== 0,
    controllerOnly,
    failure: connectFailure,
    retry: !!invite,
  }));
  ui.stage.classList.toggle('connect-up', !!phase);
  ui.stage.classList.toggle('connect-loading', !!phase && phase !== 'controller');
}

/** The connection is gone and does not come back: the connecting screen says why, with Join again and Back. */
function connectLost(title, text) {
  leaveStage();
  connectFailure = { title, text };
  syncConnect();
}

/** A button of the connecting screen when it did not work: Join again, or Back as the session's card has it. */
function connectAction(id) {
  if (!connectFailure) return;
  connectFailure = null;
  if (id === 'retry' && invite) join();
  else if (invite) showJoin();
  else show(ui.landing);
}

/**
 * The card after a good session: half an hour or more with somebody, at most once in 30 days, never
 * to a supporter, once the page is back at its join card with nothing else open.
 */
function maybeShowSupport() {
  if ((!supportPending && !nightPending) || session || joining || ui.join.hidden || document.querySelector('dialog[open]')) return;
  const pending = supportPending;
  supportPending = null;
  const night = nightPending;
  nightPending = null;
  const noteNight = () => {
    if (night) gameNightNote(() => showGameNight(night));
  };
  if (!pending) {
    noteNight();
    return;
  }
  skins.refresh().then(() => {
    if (!supportNoticeDue(localStorage, skins.supporter)) {
      noteNight();
      return;
    }
    supportNoticeShown(localStorage);
    const card = openSupportNotice({ minutes: pending.minutes, people: pending.people, source: looksSource(), onGift: () => friends.show(),
      onNight: night ? () => showGameNight(night) : null });
    // Closed without the evening's pictures: the note offers them still
    if (night) card.addEventListener('close', () => {
      if (card.returnValue !== 'night') noteNight();
    });
  });
}

/** The evening's game and console, as the page knows them (a listed room's, or the invite's). */
function nightGame() {
  const room = invite ? headRoom() || invite.recent : null;
  const kind = session && session.welcome ? consoleOf(session.welcome.stream) : invite ? inviteHost().console : '';
  return { game: room && room.game ? room.game : '', console: consoleName(kind) || '' };
}

/** "Your game night": everybody (oneself first, with one's picture and controller), the four pictures. */
function showGameNight(night) {
  const own = { name: $('join-name').value.trim() || recall('psrpt.name') || 'You',
    avatarUrl: avatar ? URL.createObjectURL(new Blob([avatar.data], { type: 'image/jpeg' })) : '', pad: ownPad() };
  const names = night.people.map((p) => p.name);
  const who = names.length > 1 ? `${names.slice(0, -1).join(', ')} and ${names[names.length - 1]}` : names[0] || '';
  openGameNight({ ...night, people: [own, ...night.people], logo: 'img/logo.svg' },
    { kicker: who ? `${lengthText(night.minutes)} with ${who}` : lengthText(night.minutes) });
}

/** Every half second of a session: who is there, how loud, which buttons (gamenight.js). */
function sampleNight() {
  if (!lastState || !gameNight.running) return;
  const s = lastState;
  const levels = sound.levelsNow(sound.micOn && !micMuted ? s.yourSlot : undefined);
  const players = s.participants.map((p) => ({ id: p.slot + 1, name: p.name, controller: !!p.controller && !!p.canControl }));
  const voice = new Map([...levels].map(([slot, v]) => [slot + 1, v]));
  const presses = new Map([...nightPresses].map(([slot, n]) => [slot + 1, n]));
  nightPresses.clear();
  gameNight.sample(players, voice, presses, nightEmotes.splice(0));
}

// ------------------------------------------------------------------ clips (clip/clips.js)

const LONGEST_CLIP = PHONE ? CLIP_LONGEST_ON_PHONE : Infinity;
function clipSeconds() {
  return gprefs ? clipLength(gprefs.clipSeconds, LONGEST_CLIP) : CLIP_SECONDS;
}

const clips = new Clips({
  wanted: () => !gprefs || gprefs.clips,
  seconds: clipSeconds,
  game: () => nightGame().game,
  tell: (seconds) => session && session.tellClip(seconds),
  onSaved: (clip) => {
    if (ui.stage.hidden) clipNote(clip, { waiting: 1, parent: document.body, onOpen: showClip });
    else clipNote(clip, { parent: ui.stage, onOpen: showClip });
  },
  onFailed: (why) => notice(why),
  onChange: () => {
    $('clips-button').hidden = !clips.list.length;
    if (menu) menu.setClips(clips.on, clips.saving, clipWords(clipSeconds()), PHONE ? '' : keyText(gprefs ? gprefs.clipKey : CLIP_KEY_USUAL));
    applyWant();
    if (clips.running && clips.buffer.on && !clips.buffer.lastPeople && lastState) clips.players(playersNow(), clipFace, clipPad);
  },
});

/** A player's own picture as its bytes: the host's, or one's own from here. */
function clipFace(slot) {
  const p = lastState && lastState.participants.find((q) => q.slot === slot);
  if (!p) return null;
  return (session && session.pictureBytes(p.avatar)) || (slot === lastState.yourSlot && avatar ? avatar.data : null);
}

/** A player's controller as everybody sees it, for a clip: its shape, its free colour, its skin's file once it was checked. */
function clipPad(p) {
  if (!p.controller) return { shape: '', colour: '', own: '', skin: null };
  const shape = shapeForController(p.controller);
  const own = shape === 'xb' ? p.lookColourXb || '' : shape === 'ds4' ? p.lookColourDs4 || '' : '';
  const q = p.look === 'skin' && lastState ? lastState.participants.find((x) => x.slot === p.slot) : null;
  return { shape, colour: p.lookColour || '', own, skin: (q && session && session.blob({ valid: true, hash: q.look.skin.hash })) || null };
}

/** One of the kept clips, the newest without an id: to cut it and make its video. */
function showClip(id = '') {
  const kept = clips.kept();
  if (!kept.length) return;
  hideClipNote();
  clips.seen();
  if (menu && menu.open) menu.close();
  openClipDialog({
    kept: () => clips.kept(),
    load: (one) => clips.load(one),
    remove: (one) => clips.remove(one),
    id: id || kept[0].id,
    supporter: !!skins.supporter,
    look: recall('psrpt.clipLook'),
    onLook: (look) => remember('psrpt.clipLook', look),
    packs: () => ownedPacks(emoteSupporter),
    save: downloadVideo,
    share: shareVideo(),
    audio: () => {
      sound.start();
      return sound.context;
    },
  });
}

function leaveStage() {
  // Clips that nobody has opened yet are said once more, on the front page
  hideClipNote();
  const left = clips.end();
  if (left.length) setTimeout(() => ui.stage.hidden && clipNote(left[0], { waiting: left.length, parent: document.body, onOpen: showClip }), 600);
  const ended = supportTally.end();
  if (ended) supportPending = ended;
  clearInterval(nightTimer);
  nightTimer = 0;
  // A good evening (as the card after it counts it): its pictures; a short one leaves none
  if (ended) {
    const people = ended.people;
    const minutes = ended.minutes;
    gameNight.end().then((night) => {
      if (!night) return;
      nightPending = { ...night, minutes, people, when: new Date(), ...nightGame() };
      setTimeout(maybeShowSupport, 900);
    });
  } else gameNight.running = false;
  connectFailure = null;
  if (connect) connect.set('', null);
  ui.stage.classList.remove('connect-up', 'connect-loading');
  if (keyMouse) keyMouse.setOn(false);
  if (desktop) desktop.setOn(false);
  if (mouseAim) mouseAim.setOn(false);
  ui.asleep.hidden = true;
  showWeak(false);
  showLobby(false);
  wakeAsked = false;
  keyMouseAllowed = false;
  desktopAllowed = false;
  clearInterval(padTimer);
  clearInterval(slowTimer);
  clearInterval(talkTimer);
  clearTimeout(idleTimer);
  clearInterval(turnTimer);
  turnTimer = 0;
  if (pad) pad.stopFeedback();
  dualsense.release();
  if (player) {
    player.close();
    player = null;
  }
  sound.reset();
  // Off, so that a microphone the browser still asks for is not opened once the session is over
  voiceOn = false;
  sound.stopMic();
  if (ownMusic) {
    ownMusic.stop();
    ownMusic = null;
  }
  clearInterval(ownMusicTimer);
  ownMusicTimer = 0;
  musicShared = false;
  musicNow = null;
  menu.setMusicNow(null, false);
  syncMusic();
  stopCamera();
  forgetCams();
  playersKey = '';
  hud.clear();
  menu.close();
  options.close();
  if (touch) touch.releaseAll();
  if (wakeLock) wakeLock.release().catch(() => {});
  wakeLock = null;
  if (document.fullscreenElement) document.exitFullscreen().catch(() => {});
  ui.chat.hidden = true;
  closeChatPickers();
  ui.banner.hidden = true;
  closeRestQuestion();
  ui.chatList.replaceChildren();
  roomMessages = [];
  roomBarKey = '';
  roomReactingTo = 0;
  roomReadSent = 0;
  unreadMention = false;
  roomInput.clear();
  menu.clearChat();
  ui.notices.replaceChildren();
  unread = 0;
  if (friends) friends.setActivity('');
  companion.changed();
}

/** @param {boolean} [sleepConsole] also asks the host to put the console to sleep */
// ------------------------------------------------------------------ the companion (docs/companion.md)

/** What the page knows, for a phone or tablet beside it (companion/guestparts.js). */
function companionView() {
  const s = session ? lastState : null;
  const name = $('join-name').value.trim();
  const night = s ? nightGame() : {};
  const own = s ? s.participants.find((p) => p.slot === s.yourSlot) : null;
  const host = s ? s.participants.find((p) => p.host) : null;
  const room = s && invite ? headRoom() || invite.recent : null;
  return {
    name: name ? `${name}’s browser` : deviceOf(navigator).name,
    version: VERSION,
    device: deviceOf(navigator).kind,
    now: performance.now(),
    date: Date.now(),
    state: s,
    players: s ? playersNow() : [],
    hostName: host ? host.name : '',
    title: (room && room.title) || '',
    game: night.game || '',
    canVoice: Sound.supported(),
    micOn: voiceOn && !micMuted && sound.micOn,
    canCamera: Camera.supported(),
    cameraOn: camera.on,
    rights: rightsNow,
    picture: hasPicture() ? { mode: prefs.mode, stats: gprefs.statsLevel !== STATS_OFF } : null,
    numbers: session && session.connected ? { mbps: numbers.mbps, loss: numbers.loss, dropped: player ? player.stats.skipped : 0 } : null,
    asleep: !!s && !!s.stream.asleep && !isTalk(s.stream),
    mayWake: !!own && (own.flags & P.PARTICIPANT_MAY_WAKE) !== 0,
    mayRest: maySleep(),
    display: hudSettings,
    packs: ownedPacks(emoteSupporter),
    chat: roomMessages,
    deleted: session ? session.chatMarks.deleted : new Set(),
    volumes: Sound.supported() ? { game: prefs.volume, voices: prefs.voiceVolume, music: prefs.musicMuted ? 0 : prefs.musicVolume } : null,
    music: { now: musicNow, list: musicList && musicNow && !musicNow.dj ? musicList.entries : null,
      own: ownIsPlaying() ? { now: ownMusic.now(), files: ownMusic.kind === 2 ? ownMusic.files.map((f) => f.title) : [] } : null },
    clips: { wanted: gprefs.clips, seconds: clipSeconds(), lengths: CLIP_LENGTHS.filter((n) => n <= LONGEST_CLIP), saving: clips.saving, kept: clips.kept() },
  };
}

/** The microphone or the webcam from afar: the browser may have to ask here first, which the press cannot wait for. */
async function companionOpens(opening, on, what) {
  const late = await Promise.race([opening.then(() => false), new Promise((r) => setTimeout(() => r(true), 4000))]);
  if (late) return `The browser asks where you play: allow the ${what} there.`;
  return on() ? '' : `The ${what} could not be switched on where you play.`;
}

/** A press on the companion: what went wrong, or '' (guestparts.js guestCan() says which are there). */
function companionAct(what, w) {
  const on = !!w.on;
  const value = Math.max(0, Math.min(100, Number(w.value) || 0));
  const general = (name, v) => {
    setGeneralPref(name, v);
    if (generalDialog) generalDialog.refresh();
    return '';
  };
  if (what === 'clips-on') return general('clips', on);
  if (what === 'clips-length') return general('clipSeconds', clipLength(w.seconds, LONGEST_CLIP));
  if (what === 'clip-remove') {
    clips.remove(String(w.id));
    return '';
  }
  if (what === 'volume') {
    if (w.id === 'game') setVolume(value);
    else if (w.id === 'voices') setVoiceVolume(value * 2);
    else if (w.id === 'music') {
      setMusicVolume(value);
      if (prefs.musicMuted && value) toggleMusic();
    }
    return '';
  }
  if (!session || !lastState) return 'No session is running.';
  if (what === 'clip') {
    if (!gprefs.clips) return 'Clips are switched off.';
    if (clips.problem) return clips.problem;
    return clips.save() ? '' : 'There is nothing to keep yet, or one was saved a moment ago.';
  }
  if (what === 'end' || what === 'end-sleep') {
    // The answer goes out first
    const rest = what === 'end-sleep' && maySleep();
    setTimeout(() => session && leave(rest), 100);
  } else if (what === 'wake') wakeConsole();
  else if (what === 'picture') setPicture(w.mode === 'zoom' || w.mode === 'stretch' ? w.mode : 'fit', prefs.zoom);
  else if (what === 'stats') {
    if (on !== (gprefs.statsLevel !== STATS_OFF)) general('statsLevel', on ? STATS_COMPACT : STATS_OFF);
  } else if (what === 'overlay' || what === 'display') return pressDisplay(hudSettings, what, w);
  else if (what === 'mic') {
    if (on && (!voiceOn || !sound.micOn)) return companionOpens(setVoice(true), () => sound.micOn, 'microphone');
    if (voiceOn) {
      micMuted = !on;
      sound.setMicMuted(micMuted);
      syncVoice();
    }
  } else if (what === 'camera') {
    if (on && !camera.on) return companionOpens(startCamera(), () => camera.on, 'webcam');
    if (!on) stopCamera();
  } else if (what === 'hear') {
    sound.setPlayerMuted(Number(w.slot), !on);
    showPlayers();
  } else if (what === 'say') {
    const text = withEmoji(String(w.text || '').trim());
    if (new TextEncoder().encode(text).length > P.MAX_CHAT_TEXT) return 'That is too long.';
    if (text && !sayInRoom(text)) return 'That did not go out. Try it again.';
  } else if (what === 'emote') sendEmote(String(w.pack), Number(w.index)); // sooner than a second after the last one it is left out
  else if (what === 'music') {
    if (w.what === 'play') {
      if (ownIsPlaying()) ownMusic.start(Number(w.index));
      else chooseMusic(Number(w.index), false);
    } else if (w.what === 'toggle') pressMusic(musicNow && musicNow.playing ? P.MUSIC_PAUSE : P.MUSIC_PLAY);
    else if (w.what === 'next') pressMusic(P.MUSIC_NEXT);
    else if (w.what === 'previous') pressMusic(P.MUSIC_PREVIOUS);
  } else if (what === 'give') session.passControl(Number(w.slot));
  else if (what === 'next-turn') session.endTurn();
  return '';
}

/** A message to everybody, from the stream menu's own field or the companion; false where it cannot go out. */
function sayInRoom(clean) {
  const id = session.sendChat(clean);
  if (!id) return false;
  mySent.add(id);
  addPendingChat(id, clean);
  return true;
}

function leave(sleepConsole = false) {
  leaving = true;
  closeRestQuestion();
  if (session) session.close(sleepConsole === true);
  session = null;
  syncControllerOff();
  leaveStage();
  showJoin();
}

/** Whether the host lets this guest put the console to sleep when leaving (from 0.8.1: the last one out). */
function maySleep() {
  const s = lastState;
  const me = s ? s.participants.find((p) => p.slot === s.yourSlot) : null;
  return !!(me && me.maySleep && session && session.connected && !reconnecting);
}

/** The question when leaving, while it is open (a <dialog> of setparts.ask()). */
let restAsking = null;

function closeRestQuestion() {
  const d = topDialog();
  if (restAsking && d && d.classList.contains('rest-ask')) d.close('dismiss');
  restAsking = null;
}

/**
 * Leaving from the menu: like the app, it asks about the console's rest mode first where the host
 * lets this guest decide, unless General → Closing the stream says "Leave it on". The question has
 * the keys and the controller until it is answered (Rest mode first); the ×, Escape and Circle stay.
 */
function askLeave() {
  if (!maySleep() || gprefs.closing === 'on') {
    leave();
    return;
  }
  if (restAsking) return;
  const host = lastState.participants.find((p) => p.host);
  const alone = lastState.participants.filter((p) => !p.host).length <= 1;
  const q = restQuestion(host && host.name ? host.name : '', alone);
  menu.close();
  padKeys.settle();
  const asked = ask(q.title, q.text, q.o);
  restAsking = asked;
  const d = topDialog();
  if (d) d.classList.add('rest-ask');
  asked.then((answer) => {
    if (restAsking !== asked) return;
    restAsking = null;
    if (answer === null || leaving) return;
    leave(answer);
  });
}

/** The connection ended without the player wanting it. */
function onClosed(reason) {
  if (leaving) return;
  session = null;
  syncControllerOff();
  applyRights(0);
  // From a streamer's viewer queue: the turn is over, nothing went wrong
  if (reason === 'turnover') {
    leaveStage();
    afterTurn = queueId;
    message('Your turn is over', 'Thanks for playing! You can get in line again for another turn.', 'Get in line again', false);
    return;
  }
  if (reason === 'kicked' || reason === 'ended') {
    leaveStage();
    message(reason === 'kicked' ? 'You were removed' : 'The session is over',
      reason === 'kicked' ? 'The host removed you from the session.' : 'The host has stopped sharing. When they share again, the same link lets you back in, unless they have a new one by then.',
      'Join again', reason === 'kicked');
    return;
  }
  // General → Reconnect by itself, switched off: the connection is gone, and Join again tries
  if (!gprefs.reconnect) {
    connectLost('The connection was lost', reason === 'reconnecting' ? 'The host lost the connection to its console.'
      : 'The connection to the host was lost.');
    return;
  }
  // The connection broke, or the host is getting its console back: try to return
  rejoin(reason === 'reconnecting'
    ? 'The host lost its console — waiting for it to come back…'
    : 'Connection to the host lost — reconnecting…');
}

async function rejoin(text) {
  reconnecting = text;
  $('banner-text').textContent = text;
  ui.banner.hidden = false;
  syncMenu();
  if (pad) pad.stopFeedback();
  sound.reset();
  const deadline = performance.now() + REJOIN_MS;
  let lastProblem = '';
  while (!leaving && performance.now() < deadline) {
    const attempt = makeSession(true);
    attempt.h.onStatus = () => {};
    session = attempt;
    try {
      await attempt.connect();
    } catch (e) {
      if (leaving || attempt !== session) return;
      session = null;
      syncControllerOff();
      lastProblem = e && e.message ? e.message : String(e);
      // A full session or a wrong version does not get better by waiting
      if (e instanceof JoinError && ['full', 'version', 'unsupported', 'refused', 'locked'].includes(e.kind)) break;
      await new Promise((resolve) => setTimeout(resolve, REJOIN_PAUSE_MS));
      continue;
    }
    if (leaving || attempt !== session) {
      attempt.close();
      return;
    }
    if (player) {
      player.close();
      player = null;
    }
    forgetCams();
    enterStage(false);
    return;
  }
  if (leaving) return;
  session = null;
  syncControllerOff();
  connectLost('The connection was lost', lastProblem || 'The connection to the host was lost.');
}

// ------------------------------------------------------------------ while playing

/** What is written on the key that catches the mouse and lets it go; "" if no key does. */
function catchKey() {
  const inputs = pad.keypad.getBindings().mouse || [];
  return inputs.length ? inputLabel(inputs[0]) : '';
}

/** What the player set for the keyboard and the mouse stays in this browser. */
function keepKeys() {
  remember('psrpt.keypad', JSON.stringify({
    bindings: pad.keypad.getBindings(), options: pad.keypad.options, keyboard: keySwitches.keyboard, mouseTouch: keySwitches.mouseTouch,
  }));
}

/**
 * While a game is on the screen, the keyboard plays and the player has switched it on
 * (Keyboard & mouse, or "Mouse aims" in the stream menu), the mouse is caught and aims, as in
 * the app. A browser only lets a page catch the mouse right after a click or a key press, so
 * `say` tells the player how, if the mouse is to aim and is not caught yet.
 */
function syncMouseAim(say) {
  if (!mouseAim) return;
  pad.keyboardOn = keySwitches.keyboard;
  if (!keySwitches.keyboard) pad.keypad.releaseAll();
  const was = mouseAim.on;
  const can = keySwitches.keyboard && MouseAim.supported();
  mouseAim.setOn(!!session && !ui.stage.hidden && can && pad.keypad.options.aim);
  if (menu) menu.setMouseAim(can, pad.keypad.options.aim, catchKey());
  if (mouseAim.on && !mouseAim.caught && (say || !was)) {
    const key = catchKey();
    notice(key ? `Click the picture, or press ${key}, and the mouse aims.` : 'Click the picture and the mouse aims.');
  }
}

/** The mouse aims, or no longer does: the switch in Keyboard & mouse, "Mouse aims" in the stream menu, the key for it. */
function setAim(on) {
  pad.keypad.setOptions({ ...pad.keypad.options, aim: on && MouseAim.supported() });
  keepKeys();
  syncMouseAim(false);
  if (keysDialog) keysDialog.sync();
}

/** The key that catches the mouse and lets it go: remembered, like the switch in Keyboard & mouse. */
function mouseKey() {
  if (!mouseAim || !MouseAim.supported() || keysElsewhere()) return;
  if (mouseAim.caught) {
    setAim(false);
    return;
  }
  // The mouse aims already and the browser gave it back (Esc), or it is to aim from now on
  if (!pad.keypad.options.aim) setAim(true);
  mouseAim.catchNow();
}

let caughtTimer = 0;

/** The mouse was just caught for aiming: for a moment, how to get it back. */
function showCaught(caught) {
  clearTimeout(caughtTimer);
  ui.caught.classList.toggle('shown', caught);
  if (!caught) return;
  const key = catchKey();
  const menuKeys = /mac|iphone|ipad/i.test(navigator.platform || '') ? '⌘O' : 'Ctrl+O';
  ui.caught.textContent = `The mouse aims · ${key ? key + ' or Esc' : 'Esc'} lets it go · ${menuKeys} opens the menu`;
  caughtTimer = setTimeout(() => ui.caught.classList.remove('shown'), 6000);
}

function padTick() {
  if (!session || !pad) return;
  // A menu, the chat or a window of the page needs the mouse back, and gets it; afterwards the
  // mouse is the game's again, if the browser still counts the click or key that closed them
  if (mouseAim && mouseAim.on) {
    const busy = typing() || keysElsewhere();
    if (mouseAim.caught && busy) {
      mouseAim.letGo();
      catchAgain = true;
    } else if (catchAgain && !busy) {
      catchAgain = false;
      mouseAim.catchNow();
    }
  }
  const state = pad.read();
  // The controller's emote wheel while Create is held
  hud.setEmoteWheel({ ...pad.emoteCombo.wheel(performance.now()), ...emoteHold() });
  // The buttons as they are on the controller, also while its D-pad swipes on the touchpad
  const raw = pad.rawButtons !== undefined ? pad.rawButtons : state.buttons;
  shownController(session);
  syncControllerOff();
  // The buttons of General → Stream menu on the controller open and close the stream menu when
  // they are let go again, as in the app; not while a window of the page or the question is in front
  const combo = gprefs.menuOn && comboHeld(raw, gprefs.menuButtons);
  if (!combo && menuComboHeld && !topDialog()) menu.toggle(true);
  menuComboHeld = combo;
  // In the menu the controller moves through it: the D-pad or the stick, Cross presses, Circle goes
  // back; in a window of the page and on the question when leaving it moves through those
  if (menu.open && !hud.editing) {
    menu.padInput(raw, state.lx, state.ly);
    padKeys.settle();
  } else navStep(raw, state.lx, state.ly);
  // While the menu, the question when leaving or a window of the page is open, or the display is
  // arranged, or the controller is disconnected, nothing goes to the game
  session.setPad(grabbed() || controllerOff ? P.emptyPad() : state);
}

// ------------------------------------------------------------------ the controller outside the game

/**
 * Where the controller moves the focus right now, as the app's controller moves through its
 * pages: a window of the page, the question when leaving, or the front page before joining and
 * on the card of a session that has ended; null while the game or the stream menu has it.
 */
function navScope() {
  // The friends' panel and a controller being taught its buttons take what they need themselves
  if (friends && friends.isOpen) return null;
  if (controllersDialog && controllersDialog.capturing) return null;
  const d = topDialog();
  if (d) return d;
  if (!ui.stage.hidden) {
    // When it did not work: Join again and Back
    if (connectFailure) return ui.connect;
    // Just talk: the controller goes through the lobby's people and its layouts, as in the app
    return lobby && lobby.shown && ui.chat.hidden && !options.isOpen ? lobby.root : null;
  }
  return ui.front;
}

/** Where the focus goes in a scope when nothing there has it: where the app's page starts. */
function navStart(scope) {
  if (scope === ui.connect) return connect.firstAction;
  if (lobby && scope === lobby.root) return lobby.startFocus();
  if (scope !== ui.front) return null;
  if (joining) return document.querySelector('.join-cancel');
  if (!ui.message.hidden) return $('message-retry');
  if (!ui.join.hidden) return $('join-button');
  return $('landing-invite');
}

/** One reading of the controller outside the game. */
function navStep(buttons, lx, ly) {
  const k = padKeys.step(buttons, lx, ly, performance.now());
  const scope = navScope();
  if (!scope) return;
  if (k.move) moveIn(scope, k.move, navStart(scope));
  if (k.press) pressFocused(scope);
  if (k.back) navBack(scope);
  // Options joins, as the Menu key on the app's Join page
  if (k.menu && scope === ui.front && !joining) {
    if (!ui.join.hidden) join();
    else if (!ui.landing.hidden && $('landing-invite').value.trim()) $('landing-form').requestSubmit();
  }
}

/** Circle: what Escape does there, or the way back, as on the app's pages. */
function navBack(scope) {
  if (lobby && scope === lobby.root) {
    lobby.back();
    return;
  }
  if (scope === ui.connect) {
    connectAction('back');
    return;
  }
  if (escapeFocused()) return;
  if (scope.tagName === 'DIALOG') cancelDialog(scope);
  else if (joining) cancelJoin();
  else if (!ui.message.hidden) $('message-ok').click();
  else if (!ui.join.hidden) $('join-back').click();
}

/** When the picture last had to start over, for telling a hiccup from a connection that cannot carry it. */
let restartsSeen = { count: 0, times: [], told: false };

/**
 * A picture that starts over again and again within seconds is not a hiccup: this
 * connection cannot carry it as the host sends it. Only the host can change that (a lower
 * bitrate), so the player is told once what to ask for.
 */
function watchPicture() {
  const restarts = session.assembler.stats.restarts;
  const now = performance.now();
  for (; restartsSeen.count < restarts; restartsSeen.count++) restartsSeen.times.push(now);
  restartsSeen.times = restartsSeen.times.filter((t) => now - t <= 20000);
  if (restartsSeen.told || restartsSeen.times.length < 3 || !hasPicture()) return;
  restartsSeen.told = true;
  notice('The picture keeps starting over: this connection cannot keep up with it. Ask the host for a lower bitrate, or join with the app instead of the browser.');
}

function slowTick() {
  if (!session) return;
  if (pad) pad.tick();
  updateStats();
  watchPicture();
  // A controller that was plugged in after joining makes the controls on the screen unnecessary
  if (touch && touch.visible && touch.auto && pad && pad.kind) setTouch(false, true);
}

function applyFeedback(f, force) {
  if (force || f.rumbleSeq !== feedback.rumble) {
    feedback.rumble = f.rumbleSeq;
    if (pad) pad.rumble(f.rumbleLeft, f.rumbleRight);
  }
  if (!dualsense.connected) return;
  if (force || f.triggerSeq !== feedback.trigger) {
    feedback.trigger = f.triggerSeq;
    if (f.triggerSeq) dualsense.setTriggers(f.triggerTypeLeft, f.triggerLeft, f.triggerTypeRight, f.triggerRight);
  }
  if (force || f.ledSeq !== feedback.led) {
    feedback.led = f.ledSeq;
    if (f.ledSeq) dualsense.setLed(f.led[0], f.led[1], f.led[2]);
  }
  if (force || f.playerIndexSeq !== feedback.player) {
    feedback.player = f.playerIndexSeq;
    if (f.playerIndexSeq) dualsense.setPlayerIndex(f.playerIndex);
  }
}

/** Everybody in the session, the way the display and the menu want them. */
/** Bring your friends: this browser's invite code and how far it is (the looks server's), onto the friends card and panel. */
function bringRefresh() {
  // Only with friends on: an invite goes on the friend card
  if (!friends || !friends.fr || !friends.fr.enabled) return;
  supporterProof.invite().then((state) => {
    if (state && friends) friends.setBring(state);
  }).catch(() => {});
}

function playersNow() {
  const s = lastState;
  if (!s) return [];
  return s.participants.map((p) => ({
    slot: p.slot,
    name: p.name,
    you: p.slot === s.yourSlot,
    // The host says who came with a browser; of itself the page knows, whatever the host's version
    web: (p.flags & P.PARTICIPANT_WEB) !== 0 || p.slot === s.yourSlot,
    host: p.host,
    // Guests watch while only the host plays ("Only me"), whatever they may do otherwise, and in
    // Each their own controller without a controller of their own
    canControl: p.canControl && (p.host || s.mixMode !== P.MIX_HOST_ONLY) && (p.host || s.mixMode !== P.MIX_EACH_OWN || p.player > 0),
    player: p.player || 0,
    // The WATCHING tag, as the app shows it: who may not play, and everybody but the host under "Only me"
    watching: !p.host && (!p.canControl || s.mixMode === P.MIX_HOST_ONLY),
    keyMouse: (p.flags & P.PARTICIPANT_KEY_MOUSE) !== 0,
    supporter: (p.flags & P.PARTICIPANT_SUPPORTER) !== 0,
    // Runs the host's viewer queue for their stream (from 1.4.2 hosts)
    runsQueue: !!p.runsQueue,
    onlyHost: !p.host && s.mixMode === P.MIX_HOST_ONLY,
    // Each their own controller: whether the host lets this one play at all, for the player menu's line
    eachOwn: s.mixMode === P.MIX_EACH_OWN,
    mayControl: !!p.canControl,
    inControl: p.inControl,
    voice: (p.media & P.MEDIA_VOICE) !== 0,
    muted: (p.media & P.MEDIA_MUTED) !== 0,
    silenced: (p.media & P.MEDIA_SILENCED) !== 0,
    mutedHere: sound.muted.has(p.slot),
    camera: (p.media & P.MEDIA_CAMERA) !== 0,
    live: (p.media & P.MEDIA_LIVE) !== 0,
    noStreams: (p.media & P.MEDIA_NO_STREAMS) !== 0,
    battery: p.battery,
    // 0: no controller at all (the keyboard and the controls on the screen count as one)
    controller: p.controller,
    avatarUrl: p.avatar.valid ? (blobUrls.get(P.hashKey(p.avatar.hash)) || '') : '',
    // Their nameplate round the picture and in the name, as the host checked it ('' for none)
    plate: p.plate || '',
    // The entrance they arrive in, as the host checked it ('' for Pop in)
    entrance: p.entrance || '',
    // How their controller looks: a free colour, or a skin once it is here and checked
    ...lookOf(p),
  }));
}

let looksFiles = null;
/**
 * Where the page's controllers come from (public rooms, the card after a good session): the looks
 * server's list and skin files, the friends panel's own (giftview.js), kept for the page's life.
 */
function looksSource() {
  if (!LOCAL_LOOKS && friends && friends.giftSource) return friends.giftSource;
  if (!looksFiles) looksFiles = LOCAL_LOOKS ? new GiftSource(null, LOCAL_LOOKS) : new GiftSource();
  return looksFiles;
}

/**
 * A player's controller for the card after a good session (friends/pad.js), on the shape they play
 * with, and the skin itself when it is here: {pad, skin}, or {} for none.
 */
function padOfPlayer(p) {
  const shape = shapeForController(p.controller);
  if (p.look === 'colour') {
    const own = shape === 'xb' ? p.lookColourXb || '' : shape === 'ds4' ? p.lookColourDs4 || '' : '';
    return { pad: { kind: 'colour', colour: p.lookColour, own, shape } };
  }
  const skin = p.look === 'skin' ? peerSkins.get(p.skinKey) || null : null;
  return skin && skin.id ? { pad: { kind: 'skin', id: skin.id, shape }, skin } : {};
}

/** A player's look for the display: {look: "colour"|"skin"|"", lookColour, lookColourDs4, lookColourXb, skinKey}. */
function lookOf(p) {
  const look = p.look || { kind: P.LOOK_NONE };
  if (look.kind === P.LOOK_COLOUR) return { look: 'colour', lookColour: look.colour, lookColourDs4: '', lookColourXb: '', skinKey: '' };
  if (look.kind === P.LOOK_COLOURS) {
    return { look: 'colour', lookColour: look.colour, lookColourDs4: look.colourDs4 || '', lookColourXb: look.colourXb || '', skinKey: '' };
  }
  if (look.kind === P.LOOK_SKIN) {
    const key = P.hashKey(look.skin.hash);
    if (peerSkins.get(key)) return { look: 'skin', lookColour: '', skinKey: key };
  }
  return { look: '', lookColour: '', skinKey: '' };
}

function showPlayers() {
  if (!lastState) return;
  const players = playersNow();
  clips.players(players, clipFace, clipPad);
  // "In control" only says something when not everybody is
  const exclusive = lastState.mixMode === P.MIX_LAST_ACTIVE || lastState.mixMode === P.MIX_HOST_ONLY;
  // What the console gets is drawn as its own controller, as the app does
  const stream = lastState.stream || {};
  const consoleShape = stream.source === P.SOURCE_CONSOLE ? (stream.ps5 ? 'ds' : 'ds4') : '';
  // The host says who is here several times a second; only what has changed is drawn again
  const key = JSON.stringify([players, exclusive, consoleShape]);
  if (key === playersKey) return;
  playersKey = key;
  hud.setPlayers(players, exclusive, consoleShape);
  menu.setPlayers(players);
  menu.setHostCheck(session ? hostCheckText(session.hostChecked) : '');
  const host = players.find((p) => p.host);
  lobby.setHost(host ? host.name : '');
  lobby.setPlayers(players, lastState.yourSlot);
  $('chat-sub').textContent = players.length > 1 ? `${players.length} players in this session`
    : 'Everybody who joins can read along';
  // Names, pictures and whose read marks count go with who is here
  drawRoomChat();
}

/** The lobby over the stage, and the display's players and webcams under it (they are in the lobby). */
function showLobby(on) {
  if (!lobby) return;
  lobby.show(on, `No game is shared · ${menuKeys()} opens the stream menu`);
  hud.root.classList.toggle('under-lobby', on);
}

/**
 * The host's game computer (SteamOS): the dock's Desktop Mode / Game Mode where the host lets
 * friends switch it, as in the app. While it switches, the connecting screen says so (syncConnect).
 */
let gcAsked = 0;
function syncGcMode(s) {
  const st = s.stream || {};
  menu.setGcMode(st.gcMode || 0, st.gcSwitching || 0);
  // It started switching: what this player asked for happens
  if (gcAsked && (st.gcSwitching === 1 || st.gcSwitching === 2)) gcAsked = 0;
}

/** The dock's Desktop Mode / Game Mode: asked first, with the app's words. */
function askGcMode() {
  const st = lastState && lastState.stream;
  if (!session || !st || !st.gcMode) return;
  const toDesktop = st.gcMode === 1;
  menu.close();
  padKeys.settle();
  ask(toDesktop ? 'Switch the game computer to Desktop Mode?' : 'Switch the game computer to Game Mode?',
    toDesktop
      ? 'Steam closes on the game computer, and with it the game that runs there. You stay connected: the desktop comes in a few seconds.\n\nThe first time, somebody at the game computer chooses on its screen what to share; it remembers it after that.'
      : 'The desktop closes on the game computer, with the programs open there, and Steam starts in Game Mode. You stay connected: the game screen comes in a few seconds.',
    { kicker: 'The game computer', yes: toDesktop ? 'Switch to Desktop Mode' : 'Switch to Game Mode' }).then((yes) => {
    if (!yes || !session) return;
    session.requestModeSwitch(toDesktop ? 2 : 1);
    const asked = Date.now();
    gcAsked = asked;
    setTimeout(() => {
      if (gcAsked !== asked) return;
      gcAsked = 0;
      notice('The game computer did not switch modes.');
    }, 10000);
  });
}

/** The console sleeps and the room stays: who may, wakes it (the connecting screen says so). */
let wakeAsked = false;
function showAsleep(s) {
  // Nobody shares a game ("Just talk" in the app): the plain view, with the app's words for it
  const talk = isTalk(s.stream);
  const asleep = !!s.stream.asleep && !talk;
  if (!asleep) wakeAsked = false;
  // Asleep, its picture is gone: once it is awake again, the screen waits for the next one
  if (asleep) pictureSeen = false;
  // Just talk opens on the lobby, as in the app; the stream menu's Lobby switch gives the plain view
  showLobby(talk && lobbyOn);
  menu.setLobby(talk, lobbyOn);
  ui.asleep.hidden = !(talk && !lobbyOn);
  if (talk) {
    menu.setAsleep({ asleep: false });
    $('asleep-text').textContent = `No game is shared. Voice chat, webcams and the chat work as in a game: ${menuKeys()} opens the stream menu, where Lobby shows everybody again.`;
  } else if (!asleep) {
    menu.setAsleep({ asleep: false });
  } else {
    const own = s.participants.find((p) => p.slot === s.yourSlot);
    const mayWake = !!own && (own.flags & P.PARTICIPANT_MAY_WAKE) !== 0;
    menu.setAsleep({ asleep, mayWake, waking: wakeAsked });
  }
  syncConnect();
}

/**
 * What opens the stream menu here: the controller's buttons (General → Stream menu on the
 * controller) while one is connected, else the keys.
 */
function menuKeys() {
  const caps = gprefs && gprefs.menuOn ? chosenButtons(gprefs.menuButtons).map((n) => MENU_CAPS[n]) : [];
  return pad && pad.kind && caps.length ? caps.join('+') : MENU_KEY;
}

/** Who plays: the panel's part, the clock on the players, and the notes about one's own turn. */
function showTurns() {
  const s = lastState;
  const now = performance.now();
  const players = s ? playersNow() : [];
  const w = s ? whoPlays(s, players, now) : null;
  menu.setWhoPlays(w);
  hud.setTurns(s ? turnTags(s, now) : null);
  // "Your turn", and half a minute before it: looked at with every new state and every tick of the clock
  if (s) for (const text of turnNotes.update(s, now).say) notice(text);
  const ticking = !!w && !!w.running;
  if (ticking && !turnTimer) turnTimer = setInterval(showTurns, 250);
  else if (!ticking && turnTimer) {
    clearInterval(turnTimer);
    turnTimer = 0;
  }
}

function wakeConsole() {
  if (!session) return;
  session.requestWake();
  wakeAsked = true;
  if (lastState) showAsleep(lastState);
}

/** Whether the host lets this player use mouse and keyboard; switched off when it stops. */
function updateKeyMouse(s) {
  const own = s.participants.find((p) => p.slot === s.yourSlot);
  const allowed = !!own && (own.flags & P.PARTICIPANT_KEY_MOUSE) !== 0 && KeyMouse.supported();
  if (allowed === keyMouseAllowed) return;
  keyMouseAllowed = allowed;
  if (!allowed && keyMouse) keyMouse.setOn(false);
  syncVoice();
}

function toggleKeyMouse() {
  if (!keyMouseAllowed) return;
  if (!keyMouse) {
    keyMouse = new KeyMouse(ui.stage, (km) => {
      if (session) session.setKeyMouse({ ...km, absolute: false });
    }, (e) => e.code === 'KeyO' && (e.ctrlKey || e.metaKey));
  }
  const on = !keyMouse.on;
  // The game or the host's computer, not both
  if (on && desktop && desktop.on) stopDesktop();
  carryTotals(desktop, keyMouse);
  keyMouse.setOn(on);
  if (keyMouse.on) notice('Click the picture to play with mouse and keyboard. Esc gives the mouse back.');
  syncVoice();
}

/**
 * The running totals of movement and wheel go on from one way to the other: the host counts
 * from the last it got, and a wheel that started again at 0 would scroll by itself.
 */
function carryTotals(from, to) {
  if (!from || !to) return;
  for (const k of ['moveX', 'moveY', 'wheelY', 'wheelX']) to.state[k] = from.state[k];
}

/** Whether the host lets this player control its computer; switched off when it takes it back. */
function updateDesktop(s) {
  const allowed = !!s.desktop;
  if (allowed === desktopAllowed) return;
  desktopAllowed = allowed;
  if (!allowed && desktop && desktop.on) {
    stopDesktop();
    notice('The host took back the control of their computer.');
  } else if (allowed) {
    // On a phone or tablet watching (a phone host's own screen takes no controller from outside):
    // the fingers go to the host's screen at once
    const me = playersNow().find((p) => p.you);
    if (TouchControls.likely() && me && me.watching && session) {
      syncVoice();
      toggleDesktop();
      notice('The host lets you control their screen now. Control the computer, in the menu, switches it off.');
      return;
    }
    notice(TouchControls.likely()
      ? 'The host lets you control their screen: Control the computer, in the menu.'
      : 'The host lets you control their computer: Control the computer, in the menu.');
  }
  syncVoice();
}

function toggleDesktop() {
  if (desktop && desktop.on) {
    stopDesktop();
  } else {
    if (!desktopAllowed || !session) return;
    if (!desktop) {
      desktop = new DesktopControl(ui.stage, () => canvasPictureRect(ui.screen), (km) => {
        if (session) session.setKeyMouse(km);
      }, (e) => e.code === 'KeyO' && (e.ctrlKey || e.metaKey), () => typing(),
      // gamescope (Steam's Game Mode) draws no pointer into the picture: ours stays seen there
      () => !(lastState && lastState.stream && lastState.stream.gcMode === 1));
    }
    if (keyMouse && keyMouse.on) keyMouse.setOn(false);
    if (mouseAim && mouseAim.caught) setAim(false);
    carryTotals(keyMouse, desktop);
    desktop.setOn(true);
    // The fingers on the picture are the host's pointer now, not the touchpad; the controller on
    // the screen steps aside while they are
    if (touch) {
      touch.surfaceOff = true;
      touchBeforeDesktop = touch.visible;
      if (touch.visible) setTouch(false, touch.auto);
    }
    menu.close();
    notice(TouchControls.likely() && !pad.gamepads().length
      ? 'You control the host\'s screen now: touch where to click, hold for the right button, two fingers scroll.'
      : `Your pointer and keys go to the host's computer now. ${menuKeys()} opens the menu.`);
  }
  syncVoice();
}

/** Back from the host's computer: what was held there is let go of, and the pointer is ours again. */
function stopDesktop() {
  if (!desktop || !desktop.on) return;
  desktop.setOn(false);
  if (touch) {
    touch.surfaceOff = false;
    if (touchBeforeDesktop) setTouch(true, touch.auto);
    touchBeforeDesktop = false;
  }
  if (session) session.setKeyMouse({ ...desktop.state, buttons: 0, keys: [], absolute: false });
}

function onState(s) {
  const before = lastState;
  lastState = s;
  applyRights(s.rights | 0);
  if (!before) showEmotePicker();
  // A look's own nameplate this page does not know yet: the looks server's list once, then drawn
  if (!platesAsked && s.participants.some((p) => p.plate && !nameplateOf(p.plate))) {
    platesAsked = true;
    looksSource().list().then(() => hud.rebuild()).catch(() => {});
  }
  supportTally.see(playersNow().map((p) => ({ ...p, ...padOfPlayer(p) })));
  updateKeyMouse(s);
  updateDesktop(s);
  showAsleep(s);
  syncGcMode(s);
  if (player) player.setCodec(s.stream.codec);
  if (clips.streamCodec !== s.stream.codec) clips.setCodec(s.stream.codec);
  sound.setGameFormat(s.audio);
  // One's own voice never lowers the music
  sound.selfSlot = s.yourSlot;
  applyFeedback(s.feedback, false);
  // The room's music: asked for once the host shares it, quietly (the dock's Music says so); what
  // is left of it goes when the host stops
  const music = P.hostSharesMusic(s);
  if (music !== musicShared) {
    musicShared = music;
    if (!music) sound.forgetMusic();
    syncMusic();
  }
  applyWant();

  const here = new Set(s.participants.map((p) => p.slot));
  if (before) {
    for (const p of before.participants) {
      if (here.has(p.slot)) continue;
      sound.forgetVoice(p.slot);
      forgetCam(p.slot);
    }
  }
  for (const p of s.participants) {
    if (!(p.media & P.MEDIA_CAMERA)) forgetCam(p.slot);
  }
  showPlayers();
  showTurns();
  if (!before) {
    syncMenu();
    companion.changed();
  }
}

function updateTalking() {
  if (!lastState) return;
  const talking = sound.talkingNow(sound.micOn && !micMuted ? lastState.yourSlot : undefined);
  clips.talking(talking);
  hud.setTalking(talking);
  lobby.setTalking(talking);
  if (menu.open) menu.setTalking(talking);
}

/** A picture has arrived: a player's, or the one of a link in the chat. */
/** The room's music in the menu: what plays, its cover once it is here, the controls where the host lets us. */
function showMusicNow() {
  if (!musicNow || (!musicNow.kind && !musicNow.jam)) {
    menu.setMusicNow(null, false);
    return;
  }
  const key = musicNow.cover.valid ? P.hashKey(musicNow.cover.hash) : '';
  let coverUrl = '';
  if (key && session) {
    keepPicture(key, session.blob(musicNow.cover));
    coverUrl = blobUrls.get(key) || '';
  }
  // A friend's music, by name (the app's card says the same)
  let djName = '';
  if (musicNow.dj && lastState) {
    const p = lastState.participants.find((q) => q.slot === musicNow.dj);
    djName = p ? p.name : '';
  }
  // Ours: ours to play, pause and skip
  const mine = ownIsPlaying();
  // The host's list: what comes next, and choosing from it where the host lets us
  const hostsList = musicNow.kind === P.MUSIC_FILES && !musicNow.dj && musicNow.list.valid;
  const listKey = hostsList ? P.hashKey(musicNow.list.hash) : '';
  if (listKey !== musicListKey) {
    musicListKey = listKey;
    musicList = null;
    const data = listKey && session ? session.blob(musicNow.list) : null;
    if (data) musicList = P.readMusicList(data);
  }
  const upNext = [];
  if (musicList) {
    for (let i = musicNow.index; i < musicList.entries.length && upNext.length < 50; i++) upNext.push({ index: i, ...musicList.entries[i] });
  }
  // Only Spotify's own addresses are opened from the room
  const jam = /^https:\/\/(open\.spotify\.com|spotify\.link)\//.test(musicNow.jam || '') ? musicNow.jam : '';
  menu.setMusicNow({ ...musicNow, coverUrl, djName: mine ? 'yours' : djName, upNext, jam,
    mayChoose: !!musicList && musicNow.guestsControl && !musicNow.dj }, mine || (musicNow.guestsControl && !musicNow.dj));
}

/** A song of the host's list now, or next: the host does it, where it lets guests. */
function chooseMusic(index, next) {
  if (!session || !musicNow || !musicNow.guestsControl || musicNow.dj || !musicNow.list.valid) return;
  session.sendMusicControl(next ? P.MUSIC_PLAY_NEXT : P.MUSIC_PLAY_INDEX, P.musicListId(musicNow.list), index);
}

/** The room's music is our own, as the host says. */
function ownIsPlaying() {
  return !!ownMusic && ownMusic.on && !!musicNow && !!musicNow.dj && !!session && !!session.welcome
    && musicNow.dj === session.welcome.slot;
}

/** Our own music to the room: made with the sound, which a joined guest has. */
function ownMusicMade() {
  if (ownMusic) return ownMusic;
  ownMusic = new OwnMusic(sound, {
    onFrame: (opus, here) => {
      if (session) session.sendMusicUp(opus);
      // Our own files are heard here too, at the Music volume; a tab is heard from the tab
      if (here && !prefs.musicMuted && prefs.musicVolume > 0) sound.pushMusic(opus);
    },
    onNow: () => sendOwnNow(),
    onEnd: () => notice('The tab stopped sharing its sound.'),
  });
  return ownMusic;
}

/** Tells the host what our own music is; again every two seconds while it plays. */
function sendOwnNow() {
  if (!session || !ownMusic) return;
  const now = ownMusic.now();
  if (now.kind && !ownMusic.wasOn) ownConfirmed = false;
  ownMusic.wasOn = !!now.kind;
  session.sendMusicNowUp(now);
  clearInterval(ownMusicTimer);
  ownMusicTimer = 0;
  if (now.kind) ownMusicTimer = setInterval(() => {
    if (session && ownMusic && ownMusic.on) session.sendMusicNowUp(ownMusic.now());
  }, 2000);
  showMusicNow();
  syncMusic();
}

/** Music files from this computer, chosen in the browser's own window. */
function chooseOwnFiles() {
  let input = $('own-music-files');
  if (!input) {
    input = document.createElement('input');
    input.type = 'file';
    input.id = 'own-music-files';
    input.multiple = true;
    input.accept = 'audio/*,.mp3,.m4a,.aac,.flac,.ogg,.oga,.opus,.wav';
    input.hidden = true;
    input.addEventListener('change', async () => {
      const files = Array.from(input.files || []);
      input.value = '';
      if (!files.length) return;
      const why = await ownMusicMade().playFiles(files);
      if (why) notice(why);
    });
    document.body.append(input);
  }
  input.click();
}

/** A press of the room's music's controls: to the host, which acts on it where it lets guests. */
function pressMusic(action, positionMs = 0) {
  // Our own: here
  if (ownIsPlaying()) {
    if (action === P.MUSIC_PLAY || action === P.MUSIC_PAUSE) ownMusic.toggle();
    else if (action === P.MUSIC_NEXT) ownMusic.next();
    else if (action === P.MUSIC_PREVIOUS) ownMusic.previous();
    else if (action === P.MUSIC_SEEK) ownMusic.seek(positionMs);
    return;
  }
  if (!session || !musicNow || !musicNow.guestsControl || musicNow.dj) return;
  session.sendMusicControl(action, musicNow.track, positionMs);
}

/** Holds a picture under its name for the page to draw; what is none, or of an absurd size, as none ('': imagecheck.js). */
function keepPicture(key, data) {
  if (!data || blobUrls.has(key)) return;
  const blob = pictureBlob(data);
  blobUrls.set(key, blob ? URL.createObjectURL(blob) : '');
}

function onBlob(ref, data) {
  const key = P.hashKey(ref.hash);
  // The host's list
  if (musicNow && musicNow.list && musicNow.list.valid && P.hashKey(musicNow.list.hash) === key) {
    musicList = P.readMusicList(data);
    musicListKey = key;
    showMusicNow();
    return;
  }
  // The cover of the room's music
  if (musicNow && musicNow.cover.valid && P.hashKey(musicNow.cover.hash) === key) {
    keepPicture(key, data);
    showMusicNow();
    return;
  }
  // A player's controller skin: drawn only once it is read and checked as the project's
  const skin = lastState && lastState.participants.some((p) => p.look && p.look.kind === P.LOOK_SKIN && P.hashKey(p.look.skin.hash) === key);
  if (skin && !peerSkins.has(key)) {
    peerSkins.set(key, null);
    readSkinFile(data).then((read) => {
      if (!read.skin) return;
      peerSkins.set(key, read.skin);
      playersKey = '';
      showPlayers();
    });
    return;
  }
  keepPicture(key, data);
  showPlayers();
  // In the chat: a player's picture, or the one of a link's preview
  drawRoomChat();
}

// ------------------------------------------------------------------ the numbers of the connection

function buildStats() {
  const row = (cls, label) => {
    const r = el('div', 'stat ' + cls);
    const value = el('b');
    r.append(value, el('span', '', label));
    ui.stats.append(r);
    return value;
  };
  // The app's rows (StreamView.qml, "Stream statistics while playing"), in its order and colours
  return {
    rate: row('rate', 'Mbps'),
    // Second, as in the app: which picture from the host
    picture: row('blue', 'original picture'),
    queue: row('blue', 'queue depth avg'),
    age: row('blue', 'pending frame age'),
    loss: row('red', 'packet loss'),
    dropped: row('red', 'dropped frames'),
    lost: row('red', 'lost frames'),
  };
}

let statRows = null;

function updateStats() {
  const now = performance.now();
  if (now - statsLast.at < 1000) return;
  const seconds = (now - statsLast.at) / 1000;
  const shown = player ? player.stats.shown : 0;
  const a = session.assembler.stats;
  const fragments = a.fragments - statsLast.fragments;
  const nacks = a.nackFragments - statsLast.nacks;
  const delivered = a.delivered || 0;
  numbers = {
    mbps: (((session.stats.bytes - statsLast.bytes) * 8) / seconds / 1e6).toFixed(1),
    fps: Math.round((shown - statsLast.shown) / seconds),
    arriving: statsLast.at ? Math.round((delivered - (statsLast.delivered || 0)) / seconds) : -1,
    loss: fragments + nacks > 0 ? (nacks / (fragments + nacks)) * 100 : 0,
  };
  // "Weak connection": over ten seconds more lost on the way than Settings' share, and frames lost for it
  const weak = weakNote.sample(now, statsLast.at && fragments + nacks > 0 ? numbers.loss : -1, a.dropped,
    gprefs ? gprefs.weakWifi : WEAK_DEFAULT_PERCENT);
  showWeak(weak && hasPicture());
  statsLast = { at: now, bytes: session.stats.bytes, shown, fragments: a.fragments, nacks: a.nackFragments, delivered };
  // What only the page knows goes into its report to the host (the host's statistics of its guests)
  session.setShownStats(player ? numbers.fps : -1, player ? player.decodeMs : -1, player ? player.stats.skipped : -1);
  if (menu.open) syncConnection();
  if (ui.stats.hidden) return;
  // The compact line of what the player chose (as in the app), or every row
  if (gprefs.statsLevel === STATS_COMPACT) {
    ui.stats.textContent = compactLine({
      shownFps: numbers.fps,
      arrivingFps: numbers.arriving,
      rttMs: session.rttMs > 0 ? session.rttMs : -1,
      mbps: Number(numbers.mbps),
      lossPercent: numbers.loss,
      framesLost: a.dropped,
      framesDropped: player ? player.stats.skipped : -1,
      decodeMs: player ? player.decodeMs : -1,
    }, gprefs.statsItems) || '…';
    return;
  }
  if (!statRows) statRows = buildStats();
  statRows.rate.textContent = numbers.mbps;
  statRows.queue.textContent = (player ? player.queueAverage : 0).toFixed(1);
  statRows.age.textContent = `${Math.round(player ? player.frameAgeMs : 0)} ms`;
  statRows.loss.textContent = `${numbers.loss.toFixed(1)}%`;
  statRows.dropped.textContent = String(player ? player.stats.skipped : 0);
  statRows.lost.textContent = String(a.dropped);
  // Which picture from the host: its lines, and which one (only a host that offers a choice says)
  const p = session.picture;
  const f = p ? (p.step === 'smaller' ? p.smaller : p.original) : null;
  statRows.picture.parentElement.hidden = !p;
  if (p) {
    statRows.picture.textContent = f && f.height ? `${f.height}p` : '–';
    statRows.picture.nextElementSibling.textContent = p.step === 'smaller' ? 'smaller picture' : 'original picture';
  }
}

/** The app's "Weak connection" note in the corner, made once. */
function showWeak(on) {
  if (!ui.weakNote) return;
  if (on && !ui.weakNote.firstChild) ui.weakNote.append(icon('wifi', 16), el('span', '', 'Weak connection'));
  ui.weakNote.hidden = !on;
}

/** Like in the app: not while the menu is in front, and not without a picture; in the corner chosen. */
function showStats() {
  const level = gprefs ? gprefs.statsLevel : STATS_OFF;
  ui.stats.hidden = level === STATS_OFF || !hasPicture() || menu.open || menu.closing;
  // The rows or the line, made anew when the level changed
  const compact = level === STATS_COMPACT;
  if (ui.stats.classList.contains('compact') !== compact) {
    ui.stats.replaceChildren();
    statRows = null;
  }
  ui.stats.classList.toggle('compact', compact);
  const corner = gprefs ? gprefs.statsCorner : 1;
  for (const [i, name] of ['corner-tl', 'corner-tr', 'corner-bl', 'corner-br'].entries())
    ui.stats.classList.toggle(name, i === corner);
  statsLast.at = 0;
  if (session && !ui.stats.hidden) updateStats();
}

// ------------------------------------------------------------------ webcams

/** Puts a webcam picture on screen and gives the one before the last back; one that is none, or of an absurd size, not. */
function showCamFrame(slot, jpeg) {
  const blob = pictureBlob(jpeg, MAX_CAM_SIDE);
  if (!blob) return;
  clips.cam(slot, jpeg);
  const url = URL.createObjectURL(blob);
  let shown = camShown.get(slot);
  if (!shown) {
    shown = [];
    camShown.set(slot, shown);
  }
  shown.push(url);
  // The picture before this one may still be on its way onto the screen
  while (shown.length > 2) URL.revokeObjectURL(shown.shift());
  hud.setCamFrame(slot, url);
  lobby.setCamFrame(slot, url);
  menu.setCamFrame(slot, url);
}

function onCamFragment(c) {
  let cam = cams.get(c.slot);
  if (!cam) {
    cam = { seq: -1, data: null, got: null, count: 0, done: 0, started: false };
    cams.set(c.slot, cam);
  }
  // Only the newest picture is collected
  if (cam.started && ((c.frameSeq - cam.done) | 0) <= 0) return;
  if (c.frameSeq !== cam.seq) {
    if (cam.seq >= 0 && ((c.frameSeq - cam.seq) | 0) < 0) return;
    cam.seq = c.frameSeq;
    cam.data = new Uint8Array(c.totalSize);
    cam.got = new Uint8Array(c.fragCount);
    cam.count = 0;
  }
  if (cam.data.length !== c.totalSize || cam.got[c.fragIndex]) return;
  cam.data.set(c.data, c.fragIndex * P.CAM_FRAGMENT_SIZE);
  cam.got[c.fragIndex] = 1;
  if (++cam.count !== cam.got.length) return;
  cam.done = cam.seq;
  cam.started = true;
  showCamFrame(c.slot, cam.data);
}

function forgetCam(slot) {
  // One's own webcam is not the host's to end
  if (lastState && slot === lastState.yourSlot && camera.on) return;
  cams.delete(slot);
  if (camShown.has(slot)) clips.cam(slot, null);
  const shown = camShown.get(slot);
  if (shown) for (const url of shown) URL.revokeObjectURL(url);
  camShown.delete(slot);
  hud.setCamFrame(slot, '');
  lobby.setCamFrame(slot, '');
  menu.setCamFrame(slot, '');
}

function forgetCams() {
  for (const slot of new Set([...cams.keys(), ...camShown.keys()])) {
    cams.delete(slot);
    for (const url of camShown.get(slot) || []) URL.revokeObjectURL(url);
    camShown.delete(slot);
    hud.setCamFrame(slot, '');
    lobby.setCamFrame(slot, '');
    menu.setCamFrame(slot, '');
  }
}

async function startCamera(source) {
  if (rightsNow & P.RIGHT_NO_CAMERA) {
    notice('The host has turned your webcam off.');
    syncVoice();
    return;
  }
  // Pressed again while the browser still asks: that one tells how it went
  const asked = !!camera.starting;
  const starting = camera.start(prefs.camSize, source);
  syncVoice();
  const problem = await starting;
  if (problem && !asked) notice(`Webcam: ${problem}`);
  syncVoice();
}

function stopCamera() {
  const was = camera.on;
  camera.stop();
  if (was && lastState) {
    const mine = lastState.yourSlot;
    for (const url of camShown.get(mine) || []) URL.revokeObjectURL(url);
    camShown.delete(mine);
    hud.setCamFrame(mine, '');
    lobby.setCamFrame(mine, '');
    menu.setCamFrame(mine, '');
  }
  syncVoice();
}

// ------------------------------------------------------------------ everybody's controller

function onInputs(inputs) {
  const states = { combined: inputs.combined };
  for (const p of inputs.players) {
    states[String(p.slot)] = p;
    // Each button pressed once, for the evening's moments (sampleNight)
    const before = nightButtons.get(p.slot) || 0;
    let down = (p.buttons & ~before) >>> 0;
    let n = 0;
    for (; down; down &= down - 1) n++;
    if (n) nightPresses.set(p.slot, (nightPresses.get(p.slot) || 0) + n);
    nightButtons.set(p.slot, p.buttons >>> 0);
  }
  hud.setPadStates(states);
  clips.presses(inputs.players);
  pressLook(states);
}

/** The others' presses heard with the picture of them, from where each controller is drawn; ours stay silent. */
function pressLook(states) {
  if (!sound.context) return;
  presses.useContext(sound.context);
  presses.configure({ on: prefs.pressSounds && hud.wantPads, volume: prefs.pressVolume });
  presses.look(states, playersNow(), lastState ? lastState.yourSlot : -1, (slot) => hud.padPlace(slot));
}

/** "Hear their button presses" and its volume (Voice & webcam › Friends' controllers), as the app's. */
function setPressSounds(on, volume) {
  if (on !== undefined) {
    prefs.pressSounds = !!on;
    remember('psrpt.pressSounds', prefs.pressSounds ? '1' : '0');
  }
  if (volume !== undefined) {
    prefs.pressVolume = Math.max(0, Math.min(100, Math.round(volume)));
    remember('psrpt.pressVolume', prefs.pressVolume);
  }
  presses.configure({ on: prefs.pressSounds && hud.wantPads && !!sound.context, volume: prefs.pressVolume });
}

// ------------------------------------------------------------------ chat

function withEmoji(text) {
  let out = text;
  // Upper or lower case alike, as in the app
  for (const [pattern, emoji] of SHORTCODE_PATTERNS) out = out.replace(pattern, emoji);
  for (const [pattern, emoji] of FACES) out = out.replace(pattern, emoji);
  return out;
}

function chatEmpty() {
  const empty = el('div', 'chat-empty');
  empty.append(el('div', 'chat-empty-icon', '💬'), el('b', '', 'No messages yet'),
    el('span', '', 'Say hi! Links get a preview, and :fire: or :) turn into emoji.'));
  return empty;
}

/**
 * The session's chat as the app's RoomChat.qml shows it: every message, oldest first, own ones
 * on their way included ({key, seq, upId, slot, name, timeMs, text, embed, host, mine, pending,
 * failed}), drawn by ./chatview.js with the reactions and read marks the host tells (session.chatMarks).
 */
let roomMessages = [];
/** The chat is drawn again when it shows: it changed while it was closed. */
let roomDirty = false;
/** At the newest message: it stays there as messages, reactions and pictures come. */
let roomStick = true;
/** The message whose quick reactions show, and the one a reaction from all emoji is for. */
let roomBarKey = '';
let roomReactingTo = 0;
/** How far this player's read mark went out. */
let roomReadSent = 0;
/** Among the messages not read yet (the chat closed): one that names this player. */
let unreadMention = false;
/** The most messages the chat keeps (the app keeps the host's log). */
const ROOM_CHAT_KEEP = 300;

function addRoomMessage(m) {
  roomMessages.push(m);
  if (roomMessages.length > ROOM_CHAT_KEEP) roomMessages.splice(0, roomMessages.length - ROOM_CHAT_KEEP);
  drawRoomChat();
}

/** This player's name in the session, as the others see it (what "@" names them by). */
function ownRoomName() {
  const s = lastState;
  const own = s ? s.participants.find((p) => p.slot === s.yourSlot) : null;
  return own ? own.name : $('join-name').value.trim();
}

/** One's own messages on their way: shown at once, as in the app (id -> its entry). */
function addPendingChat(id, text, reply = 0) {
  const s = lastState;
  const own = s ? s.participants.find((p) => p.slot === s.yourSlot) : null;
  roomStick = true;
  addRoomMessage({ key: `p${id}`, seq: 0, upId: id, slot: s ? s.yourSlot : 0, name: own ? own.name : 'You', timeMs: Date.now(),
    text, embed: null, host: false, mine: true, pending: true, failed: false, reply });
  menu.addChat({ slot: s ? s.yourSlot : 0, name: own ? own.name : 'You', text, embed: null, pending: true, id });
}

/** The host has it: the message shows as everybody's does. */
function chatArrived(id) {
  const at = roomMessages.findIndex((m) => m.pending && m.upId === id);
  if (at < 0) return;
  roomMessages.splice(at, 1);
  menu.chatSettled(id, false);
}

function chatFailed(id) {
  const m = roomMessages.find((x) => x.pending && x.upId === id);
  if (!m) return;
  m.pending = false;
  m.failed = true;
  drawRoomChat();
  menu.chatSettled(id, true);
}

function onChat(m) {
  const s = lastState;
  const mine = !!s && m.slot === s.yourSlot && mySent.has(m.upId);
  if (mine) chatArrived(m.upId);
  const who = s ? s.participants.find((p) => p.slot === m.slot) : null;
  const name = m.name || `Player ${m.slot + 1}`;
  const embed = m.embed && /^https?:\/\//i.test(m.embed.url) ? m.embed : null;
  if (mine) roomStick = true;
  addRoomMessage({ key: `m${m.seq}`, seq: m.seq, upId: m.upId, slot: m.slot, name, timeMs: m.timeMs, text: m.text, embed,
    host: who ? who.host : m.slot === 0, mine, pending: false, failed: false, reply: m.reply || 0 });
  // The last messages also show in the stream menu's panel
  menu.addChat({ slot: m.slot, name, text: m.text, embed, seq: m.seq });
  if (m.history) return;
  if (mine) return;
  // What somebody else wrote: for a few seconds on the game picture, unless the chat is open anyway
  hud.chatMessage({ slot: m.slot, name, text: m.text, embed: m.embed && m.embed.url ? m.embed : null });
  if (ui.chat.hidden) {
    unread++;
    // A message that names this player: "@" on the badge (the app's PlayTogetherBar)
    if (mentions(m.text, ownRoomName())) unreadMention = true;
    menu.setUnread(unread, unreadMention);
  }
}

/** Somebody read further, reacted, or deleted a message (the host's marks have changed). */
function onChatMarks(marks) {
  for (const seq of marks.deleted) menu.chatDeleted(seq);
  // No answering a message that is gone
  const reply = roomInput.reply;
  if (reply && marks.deleted.has(reply.seq)) roomInput.setReply(null);
  drawRoomChat();
}

/** Deletes an own message for everybody, once the player says so. */
async function roomDelete(seq) {
  if (!session || !seq || !(await askDelete())) return;
  session.deleteChat(seq);
}

function blobUrl(ref) {
  return ref && ref.valid ? blobUrls.get(P.hashKey(ref.hash)) || '' : '';
}

const twoDigits = (n) => String(n).padStart(2, '0');

/** A message's time, as the app's chat has it: hh:mm. */
function chatTime(ms) {
  const d = new Date(ms);
  return `${twoDigits(d.getHours())}:${twoDigits(d.getMinutes())}`;
}

/** The read mark: up to the newest message everybody has (own ones on their way have no number yet). */
function markRoomRead() {
  if (!session || ui.chat.hidden || document.visibilityState !== 'visible') return;
  let newest = 0;
  for (const m of roomMessages) newest = Math.max(newest, m.seq || 0);
  if (newest > roomReadSent) {
    roomReadSent = newest;
    session.setChatRead(newest);
  }
}

/** Gives a reaction to a message, or takes it back if it was given already (the app's coplayReact). */
function roomReact(seq, emoji) {
  if (!session || !seq) return;
  const given = session.reacted(seq, emoji);
  // Over the limits the host would refuse it: not asked at all
  if (!given && session.welcome) {
    const kinds = session.chatMarks.reactions.get(seq);
    if (kinds) {
      let mine = 0;
      for (const slots of kinds.values()) if (slots.includes(session.welcome.slot)) mine++;
      if (mine >= P.MAX_REACTIONS_PER_PLAYER || (!kinds.has(emoji) && kinds.size >= P.MAX_REACTION_KINDS)) return;
    }
  }
  session.react(seq, emoji, !given);
}

function drawRoomChat() {
  if (ui.chat.hidden) {
    roomDirty = true;
    return;
  }
  roomDirty = false;
  const list = ui.chatList;
  const s = lastState;
  const own = s ? s.yourSlot : -1;
  const marks = session ? session.chatMarks : P.newChatMarks();
  const players = s ? s.participants.map((p) => ({ slot: p.slot, name: p.name, avatar: blobUrl(p.avatar), you: p.slot === own })) : [];
  const readers = placeRoomReaders(roomMessages, marks.read, players);
  const atEnd = list.scrollHeight - list.scrollTop - list.clientHeight < 40;
  const keep = list.scrollTop;
  const bySeq = new Map(roomMessages.filter((m) => m.seq).map((m) => [m.seq, m]));
  const me = ownRoomName();
  // "@Name" is drawn for whoever is here, oneself too; the list after "@" offers the others
  const names = players.map((p) => p.name);
  roomInput.setPeople(players.filter((p) => !p.you).map((p) => ({ name: p.name, avatar: p.avatar })));
  /** What a reply answers: the message while the chat has it (deleted: said so), else only that it was earlier. */
  const quoteOf = (seq) => {
    const o = bySeq.get(seq);
    if (!o) return { name: '', text: 'A message from earlier', earlier: true };
    const gone = marks.deleted.has(seq);
    return { name: o.name, color: SLOT_COLORS[o.slot % SLOT_COLORS.length], deleted: gone,
      text: gone ? 'Deleted message' : oneLine(o.text || (o.embed ? o.embed.title || o.embed.url : '')) };
  };
  const shown = roomMessages.map((m, i) => {
    const who = players.find((p) => p.slot === m.slot);
    const deleted = !!m.seq && marks.deleted.has(m.seq);
    return chatMessage({
      key: m.key,
      mine: m.mine,
      first: roomRunStarts(roomMessages, i),
      showAuthor: true,
      name: m.name,
      nameColor: SLOT_COLORS[m.slot % SLOT_COLORS.length],
      avatar: who ? who.avatar : '',
      host: m.host,
      text: m.text,
      dim: m.pending,
      deleted,
      quote: m.reply ? quoteOf(m.reply) : null,
      onQuote: m.reply ? () => flashMessage(list, `m${m.reply}`) : null,
      names,
      mentionsMe: !m.mine && mentions(m.text, me),
      embed: m.embed ? { url: m.embed.url, site: m.embed.site, title: m.embed.title, description: m.embed.description,
        image: blobUrl(m.embed.image) } : null,
      status: m.failed ? 'Not sent — the host did not answer' : m.pending ? 'Sending…' : chatTime(m.timeMs),
      statusBad: m.failed,
      reactions: roomReactions(marks, m.seq, own),
      readers: readers.get(i) || [],
      // Reactions, replies and deleting need the host's number for the message
      canReact: !!m.seq && !m.pending,
      onReact: (emoji) => roomReact(m.seq, emoji),
      // "Replying to yourself" for one's own, as the app's RoomChat says it
      onReply: m.seq && !m.pending ? () => roomInput.setReply({ seq: m.seq, name: m.mine ? 'yourself' : m.name, text: oneLine(m.text) }) : null,
      onDelete: m.mine && m.seq && !m.pending ? () => roomDelete(m.seq) : null,
      onMore: () => {
        roomReactingTo = m.seq;
        roomReactPicker.open();
      },
      barOpen: roomBarKey === m.key,
      onBar: (open) => {
        roomBarKey = open ? m.key : roomBarKey === m.key ? '' : roomBarKey;
      },
    });
  });
  list.replaceChildren(...shown);
  if (!roomMessages.length) list.append(chatEmpty());
  if (roomStick || atEnd) list.scrollTop = list.scrollHeight;
  else list.scrollTop = keep;
  roomStick = false;
  markRoomRead();
}

function openChat(open) {
  ui.chat.hidden = !open;
  hud.chatOpen = open;
  if (open) {
    unread = 0;
    unreadMention = false;
    menu.setUnread(0);
    roomStick = true;
    drawRoomChat();
    roomInput.input.focus();
  } else {
    roomInput.input.blur();
    roomInput.picker.close();
    roomReactPicker.close();
  }
  wake();
}

/** Closes an open emoji picker of the chat; false if none was open. */
function closeChatPickers() {
  if (!roomInput.picker.isOpen && !roomReactPicker.isOpen) return roomInput.closeExtras();
  roomInput.picker.close();
  roomReactPicker.close();
  return true;
}

// ------------------------------------------------------------------ the stream menu

/** The connection line of the menu. */
function syncConnection() {
  const host = lastState ? lastState.participants.find((p) => p.host) : null;
  menu.setConnection({
    connected: !!session && session.connected && !reconnecting,
    reconnecting,
    where: host && host.name ? host.name : 'the host',
    mbps: numbers.mbps,
    loss: numbers.loss,
    dropped: player ? player.stats.skipped : 0,
  });
}

/** One's own switches, here and for the others. */
function syncVoice() {
  if (session) {
    session.setMedia(mediaFlags());
    applyWant();
  }
  if (!menu) return;
  menu.setVoice({
    voice: Sound.supported(),
    voiceOn,
    micMuted: voiceOn && (micMuted || !sound.micOn),
    micStarting: !micMuted && !!sound.micStarting,
    deafened,
    cam: Camera.supported(),
    camOn: camera.on,
    camStarting: !!camera.starting,
    camSize: prefs.camSize,
    pictureOff: !hasPicture(),
    pictureSwitch: VideoPlayer.supported(),
    keyMouse: keyMouseAllowed,
    keyMouseOn: !!keyMouse && keyMouse.on,
    desktop: desktopAllowed,
    desktopOn: !!desktop && desktop.on,
    noStreams: prefs.noStreams,
  });
  // The sound may only have started just now (joining the voice chat): the music with it
  syncMusic();
}

function controllerNote() {
  if (dualsense.connected) {
    return dualsense.live ? 'DualSense: touchpad, motion sensors, adaptive triggers and the light bar are in use.'
      : 'DualSense opened. Waiting for the controller to answer…';
  }
  if (pad && pad.kind) return `${controllerName(pad.kind)} connected.${pad.canRumble() ? '' : ' This browser cannot make it rumble.'}`;
  return 'No controller seen yet: press a button on it. The keyboard and the controls on the screen work without one.';
}

function syncController() {
  menu.setMenuKey(menuKeys());
  $('menu-handle-key').textContent = menuKeys();
  menu.setController({
    touch: !!(touch && touch.visible),
    rumble: cprefs.rumble,
    dualsense: DualSense.supported(),
    dualsenseOn: dualsense.connected,
    note: controllerNote(),
    padKind: pad ? pad.kind : 0,
  });
}

/** A setting of the window Controllers has changed, or the stream menu's quick Rumble strength. */
function setControllerPref(name, value) {
  const entry = controllerPrefEntry(name, value);
  if (entry) remember(entry[0], entry[1]);
  cprefs = { ...cprefs, [name]: value };
  applyControllerPrefs(pad, cprefs);
  if (name === 'rumble') applyWant();
  if (menu) syncController();
  if (controllersDialog && $('controllers').open) controllersDialog.refresh();
}

/** A setting of the window General has changed. */
function setGeneralPref(name, value) {
  const entry = generalPrefEntry(name, value);
  if (entry) remember(entry[0], entry[1]);
  gprefs = { ...gprefs, [name]: value };
  if (name.startsWith('clip')) clips.sync();
  // What the lines that name the stream menu's buttons say
  if (menu) syncController();
  // The stream statistics: their level, corner and line as chosen
  if (name.startsWith('stats') && menu) {
    syncPictureMenu();
    showStats();
  }
}

/** Which picture the host sends, and why: in the menu and the stats. */
function syncHostPicture() {
  if (menu) menu.setHostPicture(session ? session.picture : null, prefs.picture);
  statsLast.at = 0;
}

/** Auto, the original or the smaller picture, from now on (the app's Settings → Picture too). */
function setHostPicture(choice) {
  prefs.picture = choice;
  remember('psrpt.picture', String(choice));
  if (session) session.setPicture(choice);
  syncHostPicture();
}

function syncMenu() {
  if (!menu) return;
  syncConnection();
  syncHostPicture();
  syncVoice();
  menu.setSound(prefs.volume, prefs.voiceVolume, Sound.supported());
  syncMusic();
  syncPictureMenu();
  syncController();
  menu.setPresets(hudSettings.presets, hudSettings.active);
  menu.setUnread(unread);
}

async function setVoice(on) {
  voiceOn = on && Sound.supported();
  if (voiceOn) {
    micMuted = false;
    // Said at once: the browser may take its time to ask for the microphone
    syncVoice();
    if (await sound.start()) await openMic();
    else {
      voiceOn = false;
      if (sound.problem) notice(sound.problem);
    }
  } else sound.stopMic();
  syncVoice();
}

function setVolume(volume) {
  prefs.volume = Math.max(0, Math.min(100, Math.round(volume)));
  sound.setGameVolume(prefs.volume / 100);
  remember('psrpt.volume', prefs.volume);
  menu.setSound(prefs.volume, prefs.voiceVolume, Sound.supported());
}

function setVoiceVolume(volume) {
  // As in the app: up to 200 %, for friends who are hard to hear
  prefs.voiceVolume = Math.max(0, Math.min(200, Math.round(volume)));
  sound.setVoiceVolume(prefs.voiceVolume / 100);
  remember('psrpt.voiceVolume', prefs.voiceVolume);
  menu.setSound(prefs.volume, prefs.voiceVolume, Sound.supported());
}

/** The dock's Music: while the host shares music and this browser plays sound. */
function syncMusic() {
  if (!menu) return;
  // Where the host lets guests play their own music, the Music menu shows (if this browser can send music)
  const mayPlay = !!musicNow && musicNow.guestsPlay && OwnMusic.supported() && !!sound.mixer;
  menu.setMusic((musicShared || mayPlay) && Sound.supported() && !!sound.mixer, !prefs.musicMuted && prefs.musicVolume > 0, mayPlay);
}

/** Music volume (Voice & webcam), 0..100 %; at 0 the host stops sending it. */
function setMusicVolume(volume) {
  prefs.musicVolume = Math.max(0, Math.min(100, Math.round(volume)));
  sound.setMusicVolume(prefs.musicVolume / 100);
  remember('psrpt.musicVolume', prefs.musicVolume);
  applyWant();
  syncMusic();
}

/** "Lower the music while someone talks" (Voice & webcam). */
function setMusicDuck(on) {
  prefs.musicDuck = !!on;
  sound.setMusicDuck(prefs.musicDuck);
  remember('psrpt.musicDuck', prefs.musicDuck ? '1' : '0');
}

/**
 * The dock's Music: off and on for this player only; while off, the host does not send it. On
 * again with the volume at 0, it comes back at the usual volume, or the button would do nothing.
 */
function toggleMusic() {
  const on = !prefs.musicMuted && prefs.musicVolume > 0;
  prefs.musicMuted = on;
  remember('psrpt.musicMuted', prefs.musicMuted ? '1' : '0');
  sound.setMusicMuted(prefs.musicMuted);
  if (!on && prefs.musicVolume === 0) setMusicVolume(70);
  applyWant();
  syncMusic();
  if (voiceDialog && $('voice').open) voiceDialog.refresh();
}

/** Fit, zoom or stretch, like the app's renderer does it. */
/** Zoom's enlargement of the fitted picture (1 outside Zoom). */
function zoomScale() {
  if (prefs.mode !== 'zoom') return 1;
  if (prefs.zoom >= 0) return 1 + prefs.zoom;
  // Towards -1 the black bars go: the picture grows until it covers everything
  const c = ui.screen;
  const W = ui.stage.clientWidth || 1;
  const H = ui.stage.clientHeight || 1;
  const sx = W / c.width;
  const sy = H / c.height;
  return 1 + (Math.max(sx, sy) / Math.min(sx, sy) - 1) * -prefs.zoom;
}

function applyPicture() {
  const fit = prefs.mode === 'stretch' ? 'fill' : 'contain';
  const scale = zoomScale();
  // HQ + spatial's canvas lies exactly over the picture's, with the picture's proportions
  for (const c of [ui.screen, ui.screenSharp]) {
    if (!c) continue;
    c.style.objectFit = fit;
    c.style.transform = scale === 1 ? '' : `scale(${scale})`;
  }
}

/**
 * How many of the screen's pixels one pixel of a w x h picture covers, as applyPicture shows it:
 * how large HQ + spatial makes it (upscale.js).
 */
function shownScale(w, h) {
  const bw = ui.screen.clientWidth;
  const bh = ui.screen.clientHeight;
  if (!bw || !bh || !w || !h) return 1;
  const fit = prefs.mode === 'stretch' ? Math.max(bw / w, bh / h) : Math.min(bw / w, bh / h);
  return fit * zoomScale() * (window.devicePixelRatio || 1);
}

/** Whether this browser can do HQ + spatial (WebGL 2), asked once. */
let upscaleSupported = null;
function canUpscale() {
  if (upscaleSupported === null) upscaleSupported = Upscaler.supported();
  return upscaleSupported;
}

/** The dock's picture controls: Fit, Zoom, Stretch, full screen, statistics, Quality. */
function syncPictureMenu() {
  menu.setPicture(prefs.mode, prefs.zoom, !!document.fullscreenElement, gprefs ? gprefs.statsLevel : 0, hasPicture(), VideoPlayer.supported());
  menu.setQuality(prefs.quality, canUpscale(), hasPicture() && VideoPlayer.supported());
}

/** Quality: 'default' (as the browser shows it) or 'spatial' (HQ + spatial), kept in this browser. */
function setQuality(quality) {
  prefs.quality = quality === 'spatial' && canUpscale() ? 'spatial' : 'default';
  remember('psrpt.quality', prefs.quality);
  if (player) player.setUpscale(prefs.quality === 'spatial');
  syncPictureMenu();
}

function setPicture(mode, zoom) {
  prefs.mode = mode;
  prefs.zoom = Math.max(-1, Math.min(4, Math.round(zoom * 100) / 100));
  remember('psrpt.pictureMode', prefs.mode);
  remember('psrpt.zoom', prefs.zoom);
  applyPicture();
  syncPictureMenu();
}

function setTouch(on, auto) {
  if (!touch) return;
  touch.auto = !!auto;
  touch.show(on);
  ui.stage.classList.toggle('touch-on', on);
  if (menu) syncController();
}

/** Shows the mouse pointer and the way into the menu for a moment. */
function wake() {
  ui.stage.classList.remove('idle');
  clearTimeout(idleTimer);
  idleTimer = setTimeout(() => {
    if (typing() || ui.handle.matches(':hover')) {
      wake();
      return;
    }
    ui.stage.classList.add('idle');
  }, 3200);
}

/** What is in front decides what else shows: as in the app, the display and the numbers make way for the menu. */
function syncFront() {
  const menuUp = menu.open || menu.closing;
  $('hud').classList.toggle('away', menuUp);
  ui.handle.hidden = menuUp || hud.editing || !ui.chat.hidden || options.isOpen;
  showStats();
}

function keyLabel(code) {
  const special = { ArrowUp: '↑', ArrowDown: '↓', ArrowLeft: '←', ArrowRight: '→', Enter: 'Enter', Backspace: '⌫' };
  return special[code] || code.replace(/^Key/, '');
}

// ------------------------------------------------------------------ wiring

function start() {
  pad = new Pad(typing);
  // Create held in a session: the emote wheel (controllers.js EmoteCombo)
  pad.emotesActive = () => !!session && !!lastState && !menu.open;
  pad.emoteCombo.send = sendEmote;
  // Your style's Emotes from your controller (off: Create is the game's alone)
  pad.emoteCombo.enabled = emoteWheelOn();
  pad.emoteCombo.packs = () => ownedPacks(emoteSupporter);
  pad.emoteCombo.packNow = emotePack;
  pad.emoteCombo.packChosen = chooseEmotePack;
  pad.emoteCombo.clip = () => clips.save();
  touch = new TouchControls(ui.touch, ui.screen);
  pad.touch = touch;
  pad.dualsense = dualsense;
  dualsense.onChange = () => {
    if (menu) syncController();
    // What the game last asked of the triggers and lights goes to the controller that has just come
    if (dualsense.connected && lastState) applyFeedback(lastState.feedback, true);
  };
  dualsense.reconnect();

  // What the player set the last time
  prefs.volume = Number(recall('psrpt.volume', '100'));
  prefs.voiceVolume = Number(recall('psrpt.voiceVolume', '100'));
  prefs.camSize = Number(recall('psrpt.camSize', '1'));
  prefs.camOn = recall('psrpt.camOn') === '1';
  chosenDevices.mic = recall(DEVICES_KEYS.mic);
  chosenDevices.camera = recall(DEVICES_KEYS.camera);
  prefs.noStreams = recall('psrpt.noStreams') === '1';
  prefs.showCams = recall('psrpt.cams', '1') !== '0';
  prefs.mode = ['fit', 'zoom', 'stretch'].includes(recall('psrpt.pictureMode')) ? recall('psrpt.pictureMode') : 'fit';
  prefs.zoom = Number(recall('psrpt.zoom', '-1'));
  if (!Number.isFinite(prefs.zoom)) prefs.zoom = -1;
  // Quality: HQ + spatial only when chosen here (off by default)
  prefs.quality = recall('psrpt.quality') === 'spatial' ? 'spatial' : 'default';
  prefs.picture = [P.PICTURE_AUTO, P.PICTURE_ORIGINAL, P.PICTURE_SMALLER].includes(Number(recall('psrpt.picture', '0')))
    ? Number(recall('psrpt.picture', '0')) : P.PICTURE_AUTO;
  // The room's music: its volume (70 % unless changed), lowered while someone talks, off in the dock
  const musicVolume = Number(recall('psrpt.musicVolume', '70'));
  prefs.musicVolume = Number.isFinite(musicVolume) ? Math.max(0, Math.min(100, Math.round(musicVolume))) : 70;
  prefs.musicDuck = recall('psrpt.musicDuck', '1') !== '0';
  prefs.musicMuted = recall('psrpt.musicMuted') === '1';
  // The others' controller presses: on, quiet, unless changed
  prefs.pressSounds = recall('psrpt.pressSounds', '1') !== '0';
  const pressVolume = Number(recall('psrpt.pressVolume', String(PRESS_VOLUME)));
  prefs.pressVolume = Number.isFinite(pressVolume) ? Math.max(0, Math.min(100, Math.round(pressVolume))) : PRESS_VOLUME;
  sound.setGameVolume(prefs.volume / 100);
  sound.setVoiceVolume(prefs.voiceVolume / 100);
  sound.setMusicVolume(prefs.musicVolume / 100);
  sound.setMusicDuck(prefs.musicDuck);
  sound.setMusicMuted(prefs.musicMuted);
  // Controllers and General, as the app's settings pages of those names: rumble, buttons by
  // position, the touchpad from the D-pad, taught controllers; leaving, reconnecting, the menu's buttons
  const kept = (key) => {
    try {
      return localStorage.getItem(key);
    } catch (e) {
      return null;
    }
  };
  cprefs = readControllerPrefs(kept);
  gprefs = readGeneralPrefs(kept);
  applyControllerPrefs(pad, cprefs);
  const stored = recall('psrpt.avatar');
  if (stored) setAvatar(base64UrlDecode(stored), false);

  // ------------------------------------------------ the display, the menu, the options
  hud = new Hud($('hud'), hudSettings);
  hud.onArrive = (slot, who) => clips.entrance(slot, who.entrance, who.name, who.seed);
  // Entrances play their sounds with the emotes' (their switch is the picker's)
  hud.setEntranceSounds(emoteSounds.on);
  lobby = new Lobby($('lobby'));
  connect = new ConnectScreen(ui.connect, { onAction: connectAction });
  hud.skinOf = (player) => (player && player.skinKey ? peerSkins.get(player.skinKey) || null : null);
  refreshOwnLook();
  hud.onWantChange = applyWant;
  hud.onEditingChange = () => syncFront();
  options = new OverlayOptions($('options'), hudSettings, {
    onArrange: () => hud.setEditing(true),
    onClose: () => syncFront(),
  });
  menu = new StreamMenu($('menu'), {
    onLeave: askLeave,
    onClip: () => {
      if (clips.save()) menu.close();
    },
    // An emote from the picker: back to the game, where it plays
    onEmote: (pack, index) => {
      if (sendEmote(pack, index)) menu.close();
    },
    onEmotePack: chooseEmotePack,
    onEmoteSounds: () => {
      emoteSounds.on = !emoteSounds.on;
      if (hud) hud.setEntranceSounds(emoteSounds.on);
      showEmotePicker();
    },
    onEmoteGet: (pack) => {
      // An earned pack (Kindred) is never sold: its button opens one's friends, to bring three
      if (packEarned(pack)) {
        menu.close();
        if (friends) friends.show();
        return;
      }
      // The pack's own Ko-fi item once the looks server names it; the window opened at once (a pop-up
      // blocker lets only a click's own window through), its address set when the list answers
      const w = window.open('', '_blank');
      if (w) w.opener = null;
      emotePackList().then((list) => {
        const kofi = list.get(pack) && list.get(pack).kofi;
        const url = kofi && /^[a-z0-9]{1,40}$/i.test(kofi) ? `https://ko-fi.com/s/${kofi}` : KOFI_SHOP;
        if (w) w.location.href = url;
        else window.open(url, '_blank', 'noopener');
      });
    },
    onChat: () => {
      menu.close();
      openChat(true);
    },
    // A message from the panel's own field, the same as from the big chat
    onSend: (text) => {
      const clean = withEmoji(text.trim());
      if (!clean || !session) return false;
      if (rightsNow & P.RIGHT_NO_CHAT) {
        notice('The host has turned the chat off for you.');
        return false;
      }
      return sayInRoom(clean);
    },
    onVoice: setVoice,
    onMic: () => {
      micMuted = !micMuted;
      sound.setMicMuted(micMuted);
      syncVoice();
    },
    onVoices: () => {
      deafened = !deafened;
      sound.setDeafened(deafened);
      syncVoice();
    },
    onCam: () => (camera.on ? stopCamera() : startCamera()),
    onWake: wakeConsole,
    onGcMode: askGcMode,
    onLobby: () => {
      lobbyOn = !lobbyOn;
      if (lastState) showAsleep(lastState);
    },
    onEndTurn: () => session && session.endTurn(),
    onPassControl: (slot) => session && session.passControl(slot),
    onVoiceSettings: () => {
      menu.close();
      voiceDialog.show();
    },
    onCompanion: () => {
      menu.close();
      companion.show();
    },
    onSkins: () => {
      menu.close();
      skinsDialog.show();
    },
    onPicture: () => setPictureOn(controllerOnly),
    onKeyMouse: () => toggleKeyMouse(),
    onDesktop: () => toggleDesktop(),
    onMutePlayer: (slot, muted) => {
      sound.setPlayerMuted(slot, muted);
      showPlayers();
    },
    onVolume: setVolume,
    onMusic: () => {
      if (musicNow && musicNow.guestsPlay && OwnMusic.supported() && sound.mixer) {
        menu.openMusicMenu({ tab: OwnMusic.tabSupported(), hear: !prefs.musicMuted && prefs.musicVolume > 0, playing: !!ownMusic && ownMusic.on });
      } else {
        toggleMusic();
      }
    },
    onMusicHear: toggleMusic,
    onMusicChoose: chooseMusic,
    onOwnFiles: chooseOwnFiles,
    onOwnTab: async () => {
      const why = await ownMusicMade().shareTab();
      if (why) notice(why);
    },
    onOwnStop: () => {
      if (ownMusic) ownMusic.stop();
    },
    onMusicToggle: () => pressMusic(musicNow && musicNow.playing ? P.MUSIC_PAUSE : P.MUSIC_PLAY),
    onMusicNext: () => pressMusic(P.MUSIC_NEXT),
    onMusicPrevious: () => pressMusic(P.MUSIC_PREVIOUS),
    onMusicSeek: (ms) => pressMusic(P.MUSIC_SEEK, ms),
    onPictureMode: (mode) => setPicture(mode, prefs.zoom),
    onQuality: (quality) => setQuality(quality),
    onHostPicture: (choice) => setHostPicture(choice),
    onZoom: (zoom) => setPicture('zoom', zoom),
    onFullscreen: () => {
      if (document.fullscreenElement) document.exitFullscreen().catch(() => {});
      else if (ui.stage.requestFullscreen) ui.stage.requestFullscreen().catch(() => {});
    },
    // Off, compact, detailed, off: as the app's button
    onStats: () => {
      setGeneralPref('statsLevel', nextLevel(gprefs.statsLevel));
      // An older page here reads this one
      remember('psrpt.stats', gprefs.statsLevel === STATS_DETAILED ? '1' : '0');
      syncPictureMenu();
      showStats();
      if (generalDialog) generalDialog.refresh();
    },
    onTouch: () => setTouch(!touch.visible, false),
    // The quick choice of Rumble strength, the same setting as under Controllers
    onRumble: (level) => setControllerPref('rumble', level),
    onControllers: () => {
      menu.close();
      controllersDialog.show();
    },
    onDualSense: async () => {
      if (dualsense.connected) dualsense.detach();
      else {
        const problem = await dualsense.request();
        if (problem) notice(problem);
      }
      syncController();
    },
    onKeys: () => {
      menu.close();
      keysDialog.show();
    },
    onControllerOff: () => {
      controllerOff = !controllerOff;
      if (session && pad) {
        shownController(session);
        // Let go of everything held right now, so nothing stays pressed in the game
        if (controllerOff) session.setPad(P.emptyPad());
      }
      syncControllerOff();
    },
    onMouseAims: () => {
      setAim(!pad.keypad.options.aim);
      // Caught as soon as the menu is closed
      catchAgain = pad.keypad.options.aim;
    },
    onPreset: (index) => hudSettings.setActive(index),
    onArrange: () => {
      menu.close();
      hud.setEditing(true);
    },
    onOptions: () => {
      menu.close();
      options.show();
      syncFront();
    },
    // The friends panel over the game, as on the start page
    onFriends: () => {
      menu.close();
      friends.show();
    },
  });
  menu.onOpenChange = (open) => {
    if (open) {
      // Nothing held keeps being held while the menu has the keys
      pad.keypad.releaseAll();
      if (touch) touch.releaseAll();
      syncMenu();
      updateTalking();
    }
    syncFront();
    wake();
  };
  hudSettings.onChange = () => {
    hud.settingsChanged();
    if (options.isOpen) options.sync();
  };
  hudSettings.onPresetsChange = () => {
    menu.setPresets(hudSettings.presets, hudSettings.active);
    if (options.isOpen) options.sync();
    hud.settingsChanged();
  };
  $('menu-handle-key').textContent = MENU_KEY;
  ui.handle.addEventListener('click', () => menu.show(false));

  // ------------------------------------------------ friends
  friends = new FriendsPanel({
    server: LOCAL_FRIENDS,
    onJoin: joinFriendRoom,
    onCount: showFriendsCount,
    // During a game, what the app's tray would say shows on the picture, as the app's notices do;
    // otherwise a notification of the system while the page is not in front (General, Notifications)
    onEvent: (kind, d, more) => {
      if (!ui.stage.hidden) notice(noticeLine(kind, d, more));
      else friends.notify(kind, d, more);
    },
    notifyWords: () => !!(gprefs && gprefs.notifyWords),
    onNotifications: () => {
      if (generalDialog) generalDialog.refresh();
    },
    // Get it under a friend's controller: a skin's item on Ko-fi (its code goes into the app), the
    // colours of this page's own controller for a free colour
    onPad: (pad, listed) => {
      if (pad.kind === 'skin') window.open(listed && listed.kofi ? `https://ko-fi.com/s/${listed.kofi}` : KOFI_SHOP, '_blank', 'noopener');
      else if (skinsDialog) skinsDialog.show();
    },
    // Bring your friends: 20 minutes played with the friend we came through, vouched for with this browser's key
    onVouch: (r) => supporterProof.vouch(r),
    onBring: () => bringRefresh(),
  });
  friendsPad();
  setInterval(bringRefresh, 3600 * 1000);
  // Bring your friends counts the time played together: every half minute in a session, who else is in it
  setInterval(() => {
    if (!session || !session.welcome || !lastState) return;
    const names = playersNow().filter((p) => !p.you).map((p) => p.name);
    if (names.length) friends.played(names, 30000);
  }, 30000);
  $('friends-button').addEventListener('click', () => friends.show());
  $('shop-button').addEventListener('click', () => friends.showShop());
  showFriendsCount(0, 0);

  // ------------------------------------------------ before the game
  // The public rooms: language choice, search and filters
  $('rooms-lang').replaceChildren(el('option', '', 'All languages'),
    ...LANGUAGES.map(([code, name]) => {
      const option = el('option', '', name);
      option.value = code;
      return option;
    }));
  $('rooms-lang').firstElementChild.value = '';
  for (const id of ['rooms-search', 'rooms-lang', 'rooms-console', 'rooms-order', 'rooms-hide-full', 'rooms-open-only', 'rooms-twitch-only']) {
    $(id).addEventListener('input', renderRooms);
    $(id).addEventListener('change', renderRooms);
  }
  $('rooms-refresh').addEventListener('click', refreshRooms);
  // Filters: under the button on a computer (the controller moves in it as in a window of the
  // page), a sheet from the foot of the screen on a phone, with language, console and order in it
  const sheet = $('rooms-sheet');
  $('rooms-filters').addEventListener('click', () => (sheet.open ? closeRoomsSheet() : openRoomsSheet()));
  $('rooms-sheet-close').addEventListener('click', () => closeRoomsSheet());
  $('rooms-sheet-done').addEventListener('click', () => closeRoomsSheet());
  $('rooms-sheet-reset').addEventListener('click', showAllRooms);
  sheet.addEventListener('close', () => $('rooms-filters').setAttribute('aria-expanded', 'false'));
  // Escape, and a click beside the small window, close it (the sheet on a phone closes by itself)
  sheet.addEventListener('keydown', (e) => {
    if (e.key === 'Escape' && sheet.open) {
      e.preventDefault();
      e.stopPropagation();
      closeRoomsSheet();
    }
  });
  sheet.addEventListener('cancel', (e) => {
    e.preventDefault();
    closeRoomsSheet();
  });
  document.addEventListener('pointerdown', (e) => {
    if (!sheet.open) return;
    const inside = sheet.contains(e.target) || $('rooms-filters').contains(e.target);
    // A modal sheet: a click on its backdrop lands on the dialog itself
    if (!inside || (e.target === sheet && sheet.matches(':modal') && !insideBox(sheet, e))) closeRoomsSheet(false);
  });
  // On a phone the public rooms under an invite wait behind one button
  $('rooms-browse').addEventListener('click', () => {
    roomsBrowsed = true;
    showRoomsBrowse();
    $('rooms-title').scrollIntoView({ block: 'start', behavior: 'smooth' });
    $('rooms-search').focus({ preventScroll: true });
  });
  // Where a phone and a computer differ in what goes where: Keyboard & mouse (beside Join on a
  // computer, under More options on a phone), and language, console and order (in the row, or in the sheet)
  const narrow = matchMedia('(max-width: 639px)');
  const placeNarrow = () => {
    if (sheet.open) closeRoomsSheet(false);
    if (narrow.matches) {
      $('join-voice-check').before($('join-keys'));
      $('rooms-sheet-choices').append($('rooms-choices'));
    } else {
      $('join-more-button').before($('join-keys'));
      $('rooms-filters').before($('rooms-choices'));
    }
    $('join-keys').classList.toggle('you-opt', !narrow.matches);
    $('join-keys').classList.toggle('small', narrow.matches);
    $('join-keys').lastElementChild.textContent = narrow.matches ? 'Keyboard & mouse…' : 'Keyboard & mouse';
    renderRooms();
    syncDocked();
  };
  narrow.addEventListener('change', placeNarrow);
  placeNarrow();
  // Join at the foot of a phone's screen: the page keeps room for it as it grows (a strip while joining)
  if (typeof ResizeObserver === 'function') new ResizeObserver(() => syncDocked()).observe(ui.dock);
  window.addEventListener('resize', syncDocked);

  $('landing-form').addEventListener('submit', (e) => {
    e.preventDefault();
    // One join at a time, as in the app
    if (joining) return;
    const error = $('landing-error');
    // A friend link: to the friends, to add them
    if (parseFriendLink($('landing-invite').value)) {
      error.hidden = true;
      friends.showLink($('landing-invite').value.trim());
      $('landing-invite').value = '';
      return;
    }
    // A streamer's viewer queue: in line at once
    const queue = queueInHash($('landing-invite').value.replace(/^[^#]*/, ''));
    if (queue) {
      $('landing-invite').value = '';
      if (!stillInLine(queue)) openQueue(queue, '');
      return;
    }
    // A supporter's room link: looked up, then joined at once, as the app's Join does
    const room = roomLinkName($('landing-invite').value);
    if (room) {
      $('landing-invite').value = '';
      openRoomLink(room, true);
      return;
    }
    // A room code: twelve digits, looked up on the list of rooms, then joined at once
    const code = parseRoomCode($('landing-invite').value.trim());
    if (code.kind !== 0) {
      if (code.kind !== 2) {
        error.textContent = 'A room code has 12 digits, like 1234 5678 9012.';
        error.hidden = false;
        return;
      }
      error.hidden = true;
      $('landing-invite').value = '';
      openRoomCode(code.digits);
      return;
    }
    const parsed = parseInvite($('landing-invite').value, LOCAL);
    if (!parsed) {
      error.textContent = 'That is not a link, invite or room code of ControlTogether. Copy the whole link your friend sent you.';
      error.hidden = false;
      return;
    }
    error.hidden = true;
    invite = parsed;
    invite.text = $('landing-invite').value.trim();
    try {
      sessionStorage.setItem('psrpt.invite', $('landing-invite').value.trim());
    } catch (err) {
      // only for this visit, then
    }
    // As the app's Join next to the invite: straight in
    join();
  });

  $('join-button').addEventListener('click', () => join());
  // Back to where a link is pasted, the recent sessions and the public rooms, as the app's Back
  $('join-back').addEventListener('click', () => {
    invite = null;
    try {
      sessionStorage.removeItem('psrpt.invite');
    } catch (e) {
      // nothing kept, then
    }
    show(ui.landing);
    $('landing-invite').focus();
  });
  // Another link opened in this tab while it is not in a session
  window.addEventListener('hashchange', () => {
    if (openFriendsFromAddress()) return;
    if (session || joining || !ui.stage.hidden) return;
    const next = readInvite();
    if (!next) return;
    if (next.queue) {
      if (!stillInLine(next.queue)) openQueue(next.queue, '');
      return;
    }
    if (next.roomLinkName) {
      openRoomLink(next.roomLinkName);
      return;
    }
    if (next.broken) {
      showBroken();
      return;
    }
    invite = next;
    showJoin();
  });
  $('join-name').addEventListener('input', () => {
    if (!avatar) showAvatar();
    syncNoName();
  });
  // Kept as it is typed, so that every way of joining takes it; friends see it too
  $('join-name').addEventListener('change', () => {
    remember('psrpt.name', $('join-name').value.trim());
    friendsProfile();
  });
  const pickAvatar = () => $('join-avatar-file').click();
  $('join-avatar').addEventListener('click', pickAvatar);
  $('join-avatar-choose').addEventListener('click', pickAvatar);
  $('join-avatar-remove').addEventListener('click', () => setAvatar(null, true));
  $('join-avatar-file').addEventListener('change', async (e) => {
    const file = e.target.files && e.target.files[0];
    e.target.value = '';
    if (!file) return;
    const data = await makeAvatar(file, P.MAX_AVATAR_SIZE);
    const warning = $('join-warning');
    if (!data) {
      warning.textContent = 'That file is not a picture this browser can read.';
      warning.hidden = false;
      return;
    }
    await setAvatar(data, true);
  });
  // More options under "You join as": opened and closed in place
  $('join-more-button').addEventListener('click', () => {
    const open = $('join-more').hidden;
    $('join-more').hidden = !open;
    $('join-more-button').setAttribute('aria-expanded', String(open));
    if (open) $('join-more').scrollIntoView({ block: 'nearest', behavior: 'smooth' });
  });
  // Voice and Webcam: the switches of the window Voice & webcam, at hand
  $('join-voice').addEventListener('change', () => {
    remember('psrpt.voice', $('join-voice').checked ? '1' : '0');
  });
  $('join-webcam').addEventListener('click', () => {
    prefs.camOn = !prefs.camOn;
    remember('psrpt.camOn', prefs.camOn ? '1' : '0');
    syncQuick();
  });

  // A session that has ended: Join again joins the same invite at once, OK goes back to it, as the app's card
  $('message-retry').addEventListener('click', () => {
    // After a turn of a streamer's queue: in line again
    if (afterTurn) {
      const again = afterTurn;
      afterTurn = '';
      openQueue(again, queueLinkName);
      return;
    }
    if (invite) join();
    else show(ui.landing);
  });
  $('message-ok').addEventListener('click', () => (invite ? showJoin() : show(ui.landing)));

  // The controller outside the game, before joining (in a session the controller's own tick sees to it)
  setInterval(() => {
    if (session && !ui.stage.hidden) return;
    const s = pad.read();
    navStep(pad.rawButtons !== undefined ? pad.rawButtons : s.buttons, s.lx, s.ly);
  }, 16);
  // The focus ring the controller shows goes once the mouse or a finger is used
  document.addEventListener('pointerdown', () => document.documentElement.classList.remove('pad-nav'), true);

  // The controller the browser sees, before joining and in the menu
  setInterval(() => {
    // The Menu button on the picture names the controller's buttons once one is seen, as the app's hints do
    if (!ui.stage.hidden && $('menu-handle-key').textContent !== menuKeys()) $('menu-handle-key').textContent = menuKeys();
    if (menu.open) syncController();
    if (ui.rooms.hidden && ui.queue.hidden) return;
    pad.read();
    if (queueWait) queueWait.setReady(!!pad.kind);
    const line = $('pad-status');
    line.classList.toggle('ok', !!pad.kind);
    const title = pad.kind ? `${controllerName(pad.kind)} ready` : 'No controller yet';
    const text = pad.kind
      ? 'Your controller plays as soon as you are in.'
      : TouchControls.likely()
        ? 'You get one on the screen. Or connect one and press a button on it.'
        : 'Press a button on it so that the browser sees it. The keyboard works too.';
    if ($('pad-status-title').textContent !== title) $('pad-status-title').textContent = title;
    if ($('pad-status-text').textContent !== text) $('pad-status-text').textContent = text;
  }, 400);

  // ------------------------------------------------ the chat
  $('chat-close').addEventListener('click', () => {
    openChat(false);
    syncFront();
  });
  // The close button as the app's (an icon button), the row to write in and the emoji as in the friends' chats
  $('chat-close').className = 'cv-icon-button';
  $('chat-close').replaceChildren(icon('close', 20));
  $('chat-close').title = 'Close';
  ui.chat.append(roomInput.el, roomInput.picker, roomReactPicker);
  document.addEventListener('visibilitychange', () => markRoomRead());

  $('banner-leave').addEventListener('click', () => leave());
  camera.onEnded = () => {
    stopCamera();
    notice('Webcam: the camera went away.');
  };

  // What the player set for the keyboard and the mouse, kept in this browser
  try {
    const kept = JSON.parse(recall('psrpt.keypad') || 'null');
    if (kept && kept.bindings) {
      // From before there was a key for the mouse: it gets the one it comes with, if that is free
      if (!kept.bindings.mouse && !Object.values(kept.bindings).some((inputs) => inputs.includes('k:F8'))) kept.bindings.mouse = ['k:F8'];
      pad.keypad.setBindings(kept.bindings);
    }
    // Until something is set: what the app starts with
    pad.keypad.setOptions(kept && kept.options ? kept.options : { ...pad.keypad.options, deadZone: 0.1 });
    if (kept && kept.keyboard === false) keySwitches.keyboard = false;
    if (kept && kept.mouseTouch === false) keySwitches.mouseTouch = false;
  } catch (e) {
    // as the page comes
  }
  pad.keyboardOn = keySwitches.keyboard;
  // Keys are the game's only while a game is on the screen
  pad.playing = () => !ui.stage.hidden;
  pad.onMouseKey = mouseKey;
  // Not while a menu or the chat is open, and not while the mouse goes to a game on the host's computer
  mouseAim = new MouseAim(ui.stage, pad.keypad, () => !typing() && !keysElsewhere(), showCaught);
  const keys = $('keys');
  keysDialog = new KeysDialog(keys, $('keys-body'), pad.keypad, {
    canAim: MouseAim.supported(),
    switches: keySwitches,
    skin: () => (hud ? hud.padSkin : 'PS5'),
    onChange: () => {
      keepKeys();
      syncMouseAim(false);
    },
  });
  $('join-keys').addEventListener('click', () => keysDialog.show());
  // Trying the microphone, the speakers and the webcam before joining
  const voice = $('voice');
  voiceDialog = new VoiceDialog(voice, $('voice-body'), {
    cameraSize: () => prefs.camSize,
    onCameraSize: (index) => {
      prefs.camSize = index;
      remember('psrpt.camSize', index);
      if (menu) syncVoice();
    },
    playing: () => !!session,
    prefs: () => ({
      voice: recall('psrpt.voice') === '1',
      startMuted: recall('psrpt.muted') === '1',
      voiceVolume: prefs.voiceVolume,
      showCams: prefs.showCams,
      noStreams: prefs.noStreams,
      camOn: prefs.camOn,
      canVoice: Sound.supported(),
      musicVolume: prefs.musicVolume,
      musicDuck: prefs.musicDuck,
      pressSounds: prefs.pressSounds,
      pressVolume: prefs.pressVolume,
    }),
    onPref: (name, value) => {
      if (name === 'voice') remember('psrpt.voice', value ? '1' : '0');
      else if (name === 'startMuted') remember('psrpt.muted', value ? '1' : '0');
      else if (name === 'voiceVolume') setVoiceVolume(value);
      else if (name === 'musicVolume') setMusicVolume(value);
      else if (name === 'musicDuck') setMusicDuck(value);
      else if (name === 'pressSounds') setPressSounds(value, undefined);
      else if (name === 'pressVolume') setPressSounds(undefined, value);
      else if (name === 'showCams') {
        prefs.showCams = !!value;
        remember('psrpt.cams', value ? '1' : '0');
        applyWant();
      } else if (name === 'noStreams') {
        prefs.noStreams = !!value;
        remember('psrpt.noStreams', value ? '1' : '0');
        syncVoice();
      } else if (name === 'camOn') {
        prefs.camOn = !!value;
        remember('psrpt.camOn', value ? '1' : '0');
      }
      // Voice and Webcam under "You join as" say the same
      if (name === 'voice' || name === 'camOn') syncQuick(); else if (name === 'micDevice' || name === 'cameraDevice') {
        // The microphone or the camera this page opens from now on (the next time it opens them)
        const which = name === 'micDevice' ? 'mic' : 'camera';
        chosenDevices[which] = String(value || '');
        if (value) remember(DEVICES_KEYS[which], value);
        else forget(DEVICES_KEYS[which]);
      }
    },
  });
  $('voice-close').addEventListener('click', () => voice.close());
  // One's own controller: the Controller shape, a free colour, the supporter key (js/skinsdialog.js)
  const skinsWindow = $('skins');
  // Your style: the nameplate (the app's), the entrance and the emotes (js/styledialog.js)
  const styleWindow = $('style');
  const styleDialog = new StyleDialog(styleWindow, $('style-body'), {
    entrances: () => skinsDialog.entrancesGroup(),
    packs: () => ownedPacks(emoteSupporter),
    pack: emotePack,
    choosePack: chooseEmotePack,
    setWheel: (on) => {
      if (pad) pad.emoteCombo.enabled = on;
    },
    shop: () => friends.showShop('emotes'),
    appDownload,
  });
  skinsDialog = new SkinsDialog(skinsWindow, $('skins-body'), skins, { onChange: refreshOwnLook, heldKind: () => (pad ? pad.kind : 0),
    ownPad: () => (pad ? pad.read() : null), ownName: () => $('join-name').value.trim(), ownPicture,
    openStyle: () => {
      skinsWindow.close();
      styleDialog.show();
    },
    styleChanged: () => styleDialog.draw() });
  $('skins-close').addEventListener('click', () => skinsWindow.close());
  $('join-skins').addEventListener('click', () => skinsDialog.show());
  $('style-close').addEventListener('click', () => styleWindow.close());
  $('join-style').addEventListener('click', () => styleDialog.show());
  $('keys-close').addEventListener('click', () => keys.close());
  // Controllers and General: the app's settings pages of those names, as far as a browser has them
  controllersDialog = new ControllersDialog($('controllers'), $('controllers-body'), pad, {
    prefs: () => cprefs,
    onPref: setControllerPref,
    onKeys: () => {
      $('controllers').close();
      keysDialog.show();
    },
  });
  generalDialog = new GeneralDialog($('general'), $('general-body'), {
    prefs: () => gprefs,
    onPref: setGeneralPref,
    // Kept by the friends panel, which has the push subscription and what the friends tell
    notifications: () => friends.notifications(),
    onNotifications: (on) => friends.setNotifications(on),
    clipsProblem: () => clips.problem || '',
    longestClip: LONGEST_CLIP,
    keys: !PHONE,
  });
  $('clips-button').addEventListener('click', () => showClip());
  $('controllers-close').addEventListener('click', () => $('controllers').close());
  $('general-close').addEventListener('click', () => $('general').close());
  // Under "You join as", in the order of the app's settings: General, Controllers, Keyboard & mouse, Voice & webcam
  $('join-general').addEventListener('click', () => generalDialog.show());
  $('join-controllers').addEventListener('click', () => controllersDialog.show());
  $('join-voice-check').addEventListener('click', () => voiceDialog.show());
  // A phone, a tablet or another window as a second screen beside this page, in a session and before one
  companion = new PageCompanion({
    dialog: $('companion'),
    body: $('companion-body'),
    recall,
    remember,
    view: () => guestLook(companionView()),
    packs: () => (session && lastState ? ownedPacks(emoteSupporter) : []),
    act: companionAct,
    playing: () => !!session && !!lastState,
    page: new URL('.', location.href).href.split(/[?#]/)[0],
    meetUrl: LOCAL_MEET || DEFAULT_MEET_URL,
    meet: LOCAL_MEET,
    openWords: PHONE ? 'Open it here' : 'Open on this computer',
  });
  $('join-companion').addEventListener('click', () => companion.show());
  $('companion-close').addEventListener('click', () => $('companion').close());

  // ------------------------------------------------ keys and the mouse
  window.addEventListener('keydown', (e) => {
    if (ui.stage.hidden) return;
    // 1 to 8 in a session: an emote of the chosen pack, unless the keyboard plays with that key
    const digit = /^(?:Digit|Numpad)([1-8])$/.exec(e.code);
    if (digit && session && lastState && !e.ctrlKey && !e.metaKey && !e.altKey && !e.shiftKey && !typing() && !menu.open
        && !friends.isOpen && ui.chat.hidden && !(pad && pad.keyboardOn && pad.keypad.bound('k:' + e.code))) {
      e.preventDefault();
      if (!e.repeat) sendEmote(emotePack(), Number(digit[1]) - 1);
      return;
    }
    // When it did not work: Return joins again (or goes back), Escape goes back, as the app's screen
    if (connectFailure) {
      if (e.key === 'Escape') {
        e.preventDefault();
        connectAction('back');
      } else if (e.key === 'Enter' && !(e.target instanceof Element && e.target.closest('.cn-actions'))) {
        e.preventDefault();
        connectAction(invite ? 'retry' : 'back');
      }
      return;
    }
    // The friends panel over the game has the keys, Escape too
    if (friends.isOpen) return;
    // The chat: the app has Ctrl+T / ⌘T, which a browser keeps for a new tab; here it is Alt+T / ⌥T
    if (e.code === 'KeyT' && e.altKey && !e.ctrlKey && !e.metaKey && !e.shiftKey) {
      e.preventDefault();
      if (menu.open) menu.close();
      openChat(ui.chat.hidden);
      return;
    }
    // Save clip, with the key chosen under General, unless the keyboard plays with it; nothing is typed with it
    if (isKey(e, gprefs ? gprefs.clipKey : CLIP_KEY_USUAL)
        && (e.ctrlKey || e.altKey || e.metaKey || !(pad && pad.keyboardOn && pad.keypad.bound('k:' + e.code)))) {
      e.preventDefault();
      if (!e.repeat) clips.save();
      return;
    }
    // The stream menu: the app's own shortcut
    if (e.code === 'KeyO' && (e.ctrlKey || e.metaKey) && !e.altKey && !e.shiftKey) {
      e.preventDefault();
      // Arranging goes on once the menu is closed again, as in the app
      menu.toggle(true);
      return;
    }
    if (e.key !== 'Escape' || e.defaultPrevented) return;
    // Escape closes what is in front; the menu, the options and arranging see to themselves
    if (hud.editing || (e.target instanceof Element && e.target.closest('#menu, #options'))) return;
    if (!ui.chat.hidden && closeChatPickers()) {
      e.preventDefault();
      roomInput.input.focus();
    } else if (!ui.chat.hidden) {
      e.preventDefault();
      openChat(false);
      syncFront();
    } else if (options.isOpen) {
      e.preventDefault();
      options.close();
    } else if (menu.open && !hud.editing) {
      // An open list first, then the menu
      e.preventDefault();
      menu.back();
    }
  }, true);
  for (const type of ['mousemove', 'mousedown', 'touchstart', 'keydown']) {
    ui.stage.addEventListener(type, wake, { passive: true });
  }
  // A browser that held the sound back lets it play at the next click or key press
  for (const type of ['pointerdown', 'keydown']) {
    window.addEventListener(type, () => sound.wake(), { passive: true });
  }
  ui.screen.addEventListener('dblclick', () => {
    // Two quick shots are not a wish for full screen
    if (mouseAim && mouseAim.caught) return;
    menu.h.onFullscreen();
  });

  // The mouse as the touchpad, as in the app: dragging on the picture with the left button
  // swipes on the touchpad, any other button presses it. Not while the mouse aims, and not
  // while it goes to a game on the host's computer.
  const mouseTouches = () => keySwitches.mouseTouch && !!session && !typing()
    && !(mouseAim && mouseAim.on) && !keysElsewhere();
  ui.screen.addEventListener('mousedown', (e) => {
    if (!mouseTouches() || e.button === 0) return;
    e.preventDefault();
    pad.mouseTouchPress = true;
  });
  window.addEventListener('mousemove', (e) => {
    // The left button alone, held on the picture
    if (e.buttons !== 1 || !mouseTouches() || (e.target !== ui.screen && !pad.mouseFinger)) return;
    const box = ui.stage.getBoundingClientRect();
    if (box.width > 0 && box.height > 0) pad.setMouseTouch({ x: (e.clientX - box.left) / box.width, y: (e.clientY - box.top) / box.height });
  });
  window.addEventListener('mouseup', (e) => {
    if (e.button === 0) pad.setMouseTouch(null);
    pad.mouseTouchPress = false;
  });
  ui.screen.addEventListener('contextmenu', (e) => {
    if (mouseTouches()) e.preventDefault();
  });
  document.addEventListener('fullscreenchange', () => {
    if (menu.open) syncPictureMenu();
  });
  window.addEventListener('resize', applyPicture);
  window.addEventListener('gamepadconnected', () => {
    if (touch.visible && touch.auto) setTouch(false, true);
  });
  // The controller went away (battery, out of reach): a phone or tablet gets its controls back,
  // unless the player has switched them by hand
  window.addEventListener('gamepaddisconnected', () => {
    setTimeout(() => {
      if (TouchControls.likely() && !pad.gamepads().length && !touch.visible && touch.auto !== false) setTouch(true, true);
    }, 300);
  });

  // Leaving the page says goodbye, so that the others do not wait for a timeout
  window.addEventListener('pagehide', () => {
    if (session) session.close();
    dualsense.close();
  });
  document.addEventListener('visibilitychange', () => {
    // Coming back to the tab: the picture starts over at once instead of catching up
    if (!document.hidden && session && session.connected) session.requestKeyframe();
    if (!document.hidden && session && navigator.wakeLock) {
      navigator.wakeLock.request('screen').then((lock) => {
        wakeLock = lock;
      }).catch(() => {});
    }
  });

  // For somebody trying things out on their own machine: a look inside from the console
  if (LOCAL) {
    window.psrpt = {
      get session() { return session; },
      get player() { return player; },
      get state() { return lastState; },
      get friends() { return friends; },
      get companion() { return companion; },
      sound,
      pad,
      touch,
      camera,
      dualsense,
      hud,
      menu,
      options,
      hudSettings,
      clips,
      startCamera,
      sizes: CAMERA_SIZES,
    };
  }

  offerInstall();
  // Get the app: on a phone or tablet the apps' page, not the download for computers
  if (PHONE) {
    $('get-app').href = appDownload();
    $('get-app').title = "The apps for Android, iPhone and iPad, on the project's website (opens in a new tab)";
  }

  recent = readRecent(recall(RECENT_KEY), LOCAL);
  fillYou();
  friendsProfile();
  // A friend link in the address is for the friends panel, not an invite
  const forFriends = friendsAddress();
  invite = readInvite();
  if (invite && invite.queue) {
    const queue = invite.queue;
    invite = null;
    openQueue(queue, '');
  } else if (invite && invite.roomLinkName) {
    const room = invite.roomLinkName;
    invite = null;
    openRoomLink(room);
  } else if (invite && invite.broken) {
    invite = null;
    showBroken();
  } else if (invite) showJoin();
  else show(ui.landing);
  if (forFriends !== null) openFriends(forFriends);
  // A phone or tablet without a controller gets one on the screen
  if (TouchControls.likely() && !pad.gamepads().length) setTouch(true, true);
}

installTooltips();
start();
