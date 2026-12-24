// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// What the page's friends panel (./panel.js) shows, worked out without a browser: the counts on
// the Friends button, a friend's line, the times, whether an invite in a chat is open, the places
// of a session, the words of the invite card. The same rules and the same English words as the
// app's gui/src/qml/FriendsPanel.qml, InviteCard.qml and MainView.qml (its Friends button).

const MONTHS = ['Jan', 'Feb', 'Mar', 'Apr', 'May', 'Jun', 'Jul', 'Aug', 'Sep', 'Oct', 'Nov', 'Dec'];

/** Sessions rarely last longer: an invite older than this is "Probably over" unless it is known to be open. */
export const INVITE_OLD_MS = 6 * 3600 * 1000;

/** Incoming friend requests among the requests. */
export function incomingCount(requests) {
  return (requests || []).filter((r) => r && r.incoming).length;
}

/** What is new for the Friends button: unread messages and requests to answer; 0 while friends are off. */
export function newsCount(fr) {
  if (!fr || !fr.enabled) return 0;
  return (fr.unread || 0) + incomingCount(fr.requests);
}

/** Friends who are not offline; 0 while friends are off. */
export function onlineCount(fr) {
  if (!fr || !fr.enabled) return 0;
  return (fr.friends || []).filter((f) => f && f.state !== 'offline').length;
}

/** The number on the button: up to 99. */
export function badgeText(n) {
  return n > 99 ? '99+' : String(n);
}

/**
 * The end of a chat's row in the list of chats, as the app's FriendsPanel.qml draws it: whether
 * its last line stands out (what is new; in a muted chat only a mention of this player), and
 * the badge: "@" for a mention of this player, else how many are unread (up to 99+), dimmed in
 * a muted chat without a mention; no badge with nothing unread.
 * @param {{unread: number, mentions: number, muted: boolean}} c
 * @returns {{loud: boolean, badge: string, quiet: boolean}}
 */
export function chatRowEnd(c) {
  const unread = (c && c.unread) || 0;
  const mentions = (c && c.mentions) || 0;
  const muted = !!(c && c.muted);
  return {
    loud: muted ? mentions > 0 : unread > 0,
    badge: unread > 0 ? (mentions > 0 ? '@' : badgeText(unread)) : '',
    quiet: muted && mentions === 0,
  };
}

/** Under a muted chat's name: "Muted", or "Muted until 21:30" (ms since 1970; 0: not muted, ""). */
export function mutedText(until) {
  if (!(until > 0)) return '';
  // Until turned back on: the end of time, as far as a clock goes
  return until > 9e14 ? 'Muted' : `Muted until ${hourText(until)}`;
}

/**
 * The chat's ⋯ menu, in the app's order (FriendsPanel.qml): Members (a group), muting, Plan a
 * time, Give a gift and Safety code (a friend), Report, then Leave (a group) or Remove and Block (a friend).
 * Each entry is [label, what]; the panel does what `what` names.
 * @param {{group: boolean, friend: boolean, muted: boolean, checked?: boolean}} c
 */
export function chatMenuEntries(c) {
  const out = [];
  if (c.group) out.push(['Members…', 'members']);
  // Muting is this device's own: nothing is sent
  if (c.muted) out.push(['Unmute', 'unmute']);
  else out.push(['Mute for 1 hour', 'mute1'], ['Mute for 8 hours', 'mute8'], ['Mute until I turn it back on', 'muteForever']);
  out.push(['Plan a time…', 'plan']);
  if (!c.group && c.friend) out.push(['Give a gift…', 'gift'], ['Safety code…', 'safety']);
  out.push(['Report…', 'report']);
  if (c.group) out.push(['Leave group…', 'leave']);
  if (!c.group && c.friend) out.push(['Remove as friend…', 'unfriend'], ['Block…', 'block']);
  return out;
}

/**
 * What a notification of the system says, as the app's tray (gui/src/tray.cpp) says it: who
 * wrote (and in which group), not what, unless the player wants the words.
 * @param {'request'|'message'|'hosting'} kind
 * @param {{name?: string, text?: string, title?: string}} d what the friends client told
 * @param {{group?: string, words?: boolean}} [o] the group's name for a message in a group; the words wanted
 * @returns {{title: string, body: string}}
 */
export function notifyText(kind, d, o = {}) {
  const name = String((d && d.name) || '').trim();
  if (kind === 'request') return { title: 'Friend request', body: `${name || 'Somebody'} wants to be your friend.` };
  if (kind === 'hosting') {
    return { title: `${name || 'A friend'} is hosting`, body: (d && d.title) || 'Join from the friends list.' };
  }
  const who = name || 'A friend';
  let body = 'New message';
  const text = String((d && d.text) || '').replace(/\s+/g, ' ').trim();
  if (o.words && text) body = text.length > 200 ? `${text.slice(0, 199)}…` : text;
  return { title: o.group ? `${who} in ${o.group}` : who, body };
}

/**
 * The same as one line on the game picture during a session (the app's notice there, the page's
 * at the top of the picture): never the words.
 */
export function noticeLine(kind, d, o = {}) {
  const name = String((d && d.name) || '').trim();
  if (kind === 'request') return `${name || 'Somebody'} wants to be your friend.`;
  if (kind === 'hosting') return d && d.title ? `${name || 'A friend'} is hosting: ${d.title}` : `${name || 'A friend'} is hosting`;
  const who = name || 'A friend';
  if (d && d.mention) return o.group ? `${who} mentioned you in ${o.group}` : `${who} mentioned you`;
  return `${o.group ? `${who} in ${o.group}` : who}: New message`;
}

/** What the button says on hover and to screen readers. */
export function buttonTip(news, online) {
  if (news > 0) return `Friends: ${news} new`;
  if (online > 0) return `Friends: ${online} online`;
  return 'Friends';
}

/** The two tabs of the lists, with what is new on each. */
export function tabLabels(incoming, unread) {
  return [incoming > 0 ? `Friends (${incoming} new)` : 'Friends', unread > 0 ? `Chats (${unread})` : 'Chats'];
}

/** One line for what a friend does right now. */
export function stateText(f) {
  if (!f || f.state === 'offline') return 'Offline';
  // What their app says ("Hosting Friday racing (2 / 4 players)") says the most
  if (f.activity) return f.activity;
  if (f.room && f.room.title) return `Hosting ${f.room.title}`;
  if (f.state === 'away') return 'Away';
  if (f.state === 'busy') return 'Busy';
  if (f.state === 'web') return 'Online in a web browser';
  return 'Online';
}

/** The colour of a status dot, as a class: good (online, in a browser), wait (away), bad (busy), off. */
export function stateTone(state) {
  if (state === 'online' || state === 'web') return 'good';
  if (state === 'away') return 'wait';
  if (state === 'busy') return 'bad';
  return 'off';
}

/** The own dot: invisible looks offline. */
export function ownPresence(myState) {
  return myState === 'invisible' ? 'offline' : myState;
}

/** The first letter of a name, for a picture there is none of. */
export function initialOf(name) {
  return (String(name || '?').trim().charAt(0) || '?').toUpperCase();
}

const two = (n) => String(n).padStart(2, '0');

/** "21:07" today, "3 Nov 21:07" on another day. */
export function timeText(ms, now = Date.now()) {
  const d = new Date(ms);
  const today = new Date(now);
  const hm = `${two(d.getHours())}:${two(d.getMinutes())}`;
  if (d.toDateString() === today.toDateString()) return hm;
  return `${d.getDate()} ${MONTHS[d.getMonth()]} ${hm}`;
}

/** What stands under a message instead of its time while it is on its way, or when it did not go. */
export function messageTime(m, now = Date.now()) {
  if (m.state === 'failed') return 'Not sent';
  if (m.state === 'sending') return 'Sending…';
  return timeText(m.at, now);
}

/** The line under a request. */
export function requestLine(r) {
  if (r.incoming) return r.text ? `“${r.text}”` : 'wants to be your friend';
  return r.unsent ? 'Not sent: the friends server did not take it' : 'Waiting for an answer';
}

/**
 * Whether an invite in the chat leads to a session that is open now: "open", "old" (sent long
 * ago, likely over) or "" (not known). An own invite is open while this device hosts it (a
 * browser never does); a friend's while their status carries the same invite.
 */
export function liveFor(message, friend, hostedInvite, nowMs) {
  const card = message && message.join;
  if (!card) return '';
  const open = message.mine ? !!hostedInvite && hostedInvite === card.invite
    : !!friend && !!friend.room && friend.room.invite === card.invite;
  if (open) return 'open';
  // Sessions rarely last longer; their status may just not show it (hidden, offline for us)
  return nowMs - (message.at || 0) > INVITE_OLD_MS ? 'old' : '';
}

/** The places of a session: how many in all (at most 16) and how many are taken. */
export function places(card) {
  const all = Math.max(0, Math.min(16, (card && card.max) || 0));
  const taken = Math.max(0, Math.min(all, (card && card.players) || 0));
  return { places: all, taken };
}

/** "2 / 4 · 2 free", or "Full: 4 / 4". */
export function placesText(taken, all) {
  return taken >= all ? `Full: ${taken} / ${all}` : `${taken} / ${all} · ${all - taken} free`;
}

export function consoleName(kind) {
  return { ps5: 'PS5', ps4: 'PS4', pc: 'PC', xbox: 'Xbox' }[kind] || '';
}

/**
 * How the session is played (the cyan badge), in the Host page's words (Who controls), with the
 * line that says what it means, as the rooms' badges have them; empty for a session without a game.
 */
export function controlText(card) {
  return controlWords(card)[0];
}

/** [the badge, the line that says what it means]; empty strings for a session without a game. */
export function controlWords(card) {
  if (!card || card.talk || !card.control) return ['', ''];
  return {
    turns: ['One at a time', 'Whoever moves takes over; the others rest.'],
    host: ['Only me', 'Only the host plays; the others watch.'],
    each: ['Each their own', 'Every player is a player of their own. For games with local multiplayer.'],
  }[card.control] || ['Together', 'Everybody\'s buttons count at the same time.'];
}

/** How one gets in (the purple badge), in the Host page's words (Who gets in). */
export function doorText(card) {
  return doorWords(card)[0];
}

/** [the badge, the line that says what it means]. */
export function doorWords(card) {
  if (!card || !card.policy) return ['', ''];
  if (card.policy === 'ask') return ['Ask to join', 'The host lets each player in first.'];
  if (card.talk) return ['Join and talk', 'No asking: you talk right away.'];
  return card.policy === 'watch' ? ['Join as viewers', 'You watch until the host lets you play.']
    : ['Join and play', 'No asking: you play right away.'];
}

/** The line under the invite's title. */
export function inviteLine(card) {
  if (!card) return '';
  if (card.talk) return 'Just talking, no game';
  if (card.game) return card.game;
  return card.host ? `Hosted by ${card.host}` : '';
}

/** Who sent it, or to whom it went. */
export function inviteWho(mine, person) {
  return mine ? `You invited ${person}` : `${person} invites you`;
}

/** The letter on the cover when there is no picture. */
export function inviteInitial(card) {
  return initialOf((card && (card.game || card.title)) || '?');
}

/**
 * What a browser that is in a session tells its friends, as the app does for a guest
 * (gui/src/qmlbackend_display.cpp): the game if it is known.
 */
export function guestActivity(game) {
  const g = String(game || '').trim();
  return g ? `Playing ${g} with friends` : 'In a session with friends';
}

/**
 * What an app that hosts tells its friends (gui/src/qmlbackend_display.cpp, the host's activity):
 * the session's card {title, game, players, max, talk} as the status says it.
 */
export function hostActivity(card) {
  const c = card || {};
  const players = Number.isInteger(c.players) ? c.players : 1;
  const max = Number.isInteger(c.max) ? c.max : players;
  const game = String(c.game || '').trim();
  if (c.talk === true) return `Just talking (${players} / ${max})`;
  if (game) return `Playing ${game} with friends (${players} / ${max})`;
  return `Hosting ${String(c.title || '').trim() || 'a session'} (${players} / ${max} players)`;
}

/**
 * The session friends may join from the status of an app that hosts: while there is room and it is
 * not closed (the desktop's), with its invite; else null.
 */
export function hostedRoom(card) {
  const c = card || {};
  if (!c.invite || c.locked === true) return null;
  if (Number.isInteger(c.players) && Number.isInteger(c.max) && c.players >= c.max) return null;
  const { locked, ...room } = c;
  return room;
}

/** The chat's button that sends the hosted session's card: "Invite to Friday racing", or without a title "Invite to my session". */
export function inviteButtonText(card) {
  const title = String((card && card.title) || '').trim();
  return title ? `Invite to ${title}` : 'Invite to my session';
}

/**
 * A friend's session as the page's join flow and its list of sessions joined before take it:
 * the fields of a room in the public list that a join card has.
 */
export function roomOfCard(card, friendName = '') {
  return {
    invite: card.invite,
    title: card.title || 'A session',
    host: card.host || friendName || 'A friend',
    game: card.game || '',
    cover: card.cover || '',
    console: card.console || '',
    control: card.talk ? '' : card.control || '',
    policy: card.policy || '',
    web: !!card.web,
    talk: !!card.talk,
    players: card.players || 0,
    max: card.max || 0,
  };
}

/** The name of a backup file, as the app suggests it. */
export function backupFileName(date = new Date()) {
  return `ControlTogether friends ${date.getFullYear()}-${two(date.getMonth() + 1)}-${two(date.getDate())}.psrpt-backup`;
}

/**
 * What Save a backup says in the apps once the app has answered (friends/appfiles.js): a backup is there only
 * when the app wrote the file. @returns {[string, string]} title and words
 */
export function backupSavedText(state) {
  if (state === 'saved') return ['Backup saved', 'Keep the file and the passphrase apart. With both, anybody can be you to your friends.'];
  const why = {
    cancelled: 'You closed the window before the file was saved, so there is no backup yet.',
    none: 'This device has no app that saves files. Use Link another device instead: a phone or computer that has your friends too can save the backup.',
    failed: 'The file could not be written. Make sure that there is free space, or choose another place, then try again.',
  }[state];
  return ['Backup not saved', why || 'The app did not answer. Start the app again, then save the backup once more.'];
}

/** Restore where the device has no app that opens files (a TV): the way without a file. */
export const NO_FILES_RESTORE = 'This device has no app that opens files. Restore the backup on a phone or computer and choose Link another device there. '
  + 'Its link goes in here, under Link to my other device.';

/**
 * What helps when the friends here can neither be read nor put aside, because what they are kept in does not open:
 * deleting it, with all else that is kept beside it. That is a page's data in the browser's settings, an app's in
 * Android's; on an iPhone or iPad only the app itself can be deleted.
 * @param {''|'android'|'ios'} app the app around the panel; '' in a browser
 * @param {string} site the page's address, as the browser's settings name it
 */
export function storeClosedText(app, site) {
  const back = 'If you had friends here, a backup file or another device that has them brings them back after that (From a backup or my other device…). Without either they are lost with the data.';
  if (!app) {
    return 'This browser cannot open what it keeps for this page. Close the page\'s other tabs, restart the browser, make sure that this device has free space, then try again.\n\n'
      + `If that never helps, delete this page's data: in the browser's settings, ${site} among the cookies and site data. All else the page keeps here goes with it: your name, settings, the sessions joined before.\n\n`
      + back;
  }
  const android = app === 'android';
  return 'The app cannot open what it keeps your friends in. Restart this device, make sure that it has free space, then try again.\n\n'
    + (android ? 'If that never helps, delete the app\'s data: in this device\'s settings, open ControlTogether among the apps, then Storage, and choose Clear storage or Clear data (clearing the cache is not enough).'
      : 'If that never helps, delete the app (Delete App; Offload App keeps the data) and install it again as the first time.')
    + ' All else in the app goes with it: consoles, settings, purchases. Before, Settings › Setting sets saves the consoles and settings of the set in use to a file'
    + `${android ? ' (not on a TV)' : ''}; after, your codes or your linked Ko-fi address bring the purchases back.\n\n`
    + back;
}

/** What is wrong with a passphrase for saving ("save") or opening ("restore") a backup; empty if nothing. */
export function passphraseProblem(mode, one, two_) {
  if (String(one || '').length < 8) return 'The passphrase needs at least 8 characters.';
  if (mode === 'save' && one !== two_) return 'The two passphrases are not the same.';
  return '';
}

/**
 * What notifications while the page is closed need in this browser: "ok", "home" (an iPhone or
 * iPad: only for the page added to the home screen, iOS 16.4 and later) or "none".
 * @param {{ua?: string, platform?: string, touchPoints?: number, standalone?: boolean, serviceWorker?: boolean, push?: boolean, notification?: boolean}} env
 */
export function pushSupport(env) {
  const ua = env.ua || '';
  // iPadOS says it is a Mac; a Mac has no touch screen
  const apple = /iPad|iPhone|iPod/.test(ua) || (env.platform === 'MacIntel' && (env.touchPoints || 0) > 1);
  if (apple && !env.standalone) return 'home';
  return env.serviceWorker && env.push && env.notification ? 'ok' : 'none';
}

// ------------------------------------------------------------------ groups, plans, read receipts, devices

const DAYS = ['Sunday', 'Monday', 'Tuesday', 'Wednesday', 'Thursday', 'Friday', 'Saturday'];

/** "3 members" under a group's name. */
export function membersText(n) {
  return n === 1 ? '1 member' : `${n} members`;
}

/** Under an own message: "Read" (a friend), "Read by 2" or "Read by everybody" (a group), or "" (not yet, or read receipts off). */
export function readText(m, members = 0) {
  if (m.read) return 'Read';
  if (m.readBy > 0) return members && m.readBy >= members - 1 ? 'Read by everybody' : `Read by ${m.readBy}`;
  return '';
}

/** Whether a message in a group shows its writer's name: the first of a run by somebody else. */
export function namedRun(messages, index, isGroup) {
  const m = messages[index];
  if (!isGroup || !m || m.mine || m.system) return false;
  const before = index > 0 ? messages[index - 1] : null;
  return !(before && before.from === m.from && !before.system);
}

/** "When: Racing?" or "When shall we play?" */
export function planTitle(plan) {
  return plan && plan.title ? `When: ${plan.title}?` : 'When shall we play?';
}

/** Per time of a plan: [yes, maybe] from everybody's answers ({fp: [0|1|2, ...]}). */
export function planTally(votes, count) {
  const out = [];
  for (let i = 0; i < count; i++) out.push([0, 0]);
  for (const answers of Object.values(votes || {})) {
    for (let i = 0; i < count; i++) {
      const a = Array.isArray(answers) ? answers[i] : 0;
      if (a === 2) out[i][0]++;
      else if (a === 1) out[i][1]++;
    }
  }
  return out;
}

/** The time most can make: most yes, then most maybe; -1 while nobody said yes or maybe. */
export function planBest(tally) {
  let best = -1;
  for (let i = 0; i < tally.length; i++) {
    if (tally[i][0] + tally[i][1] === 0) continue;
    if (best < 0 || tally[i][0] > tally[best][0] || (tally[i][0] === tally[best][0] && tally[i][1] > tally[best][1])) best = i;
  }
  return best;
}

/** "3 yes" or "1 yes · 1 maybe" */
export function planCount(yes, maybe) {
  return maybe > 0 ? `${yes} yes · ${maybe} maybe` : `${yes} yes`;
}

/** The day of a plan's time: "Today", "Tomorrow" or "Wed 25 Nov". */
export function dayText(ms, now = Date.now()) {
  const d = new Date(ms);
  const today = new Date(now);
  const tomorrow = new Date(today.getFullYear(), today.getMonth(), today.getDate() + 1);
  if (d.toDateString() === today.toDateString()) return 'Today';
  if (d.toDateString() === tomorrow.toDateString()) return 'Tomorrow';
  return `${DAYS[d.getDay()].slice(0, 3)} ${d.getDate()} ${MONTHS[d.getMonth()]}`;
}

/** "20:00" */
export function hourText(ms) {
  const d = new Date(ms);
  return `${two(d.getHours())}:${two(d.getMinutes())}`;
}

/** A time on the sheet that makes a plan: "Wednesday 25 Nov, 20:00". */
export function planTimeText(ms) {
  const d = new Date(ms);
  return `${DAYS[d.getDay()]} ${d.getDate()} ${MONTHS[d.getMonth()]}, ${hourText(ms)}`;
}

/** The hours to choose from for a plan, as the app offers them (20:00 first chosen). */
export const PLAN_HOURS = ['14:00', '15:00', '16:00', '17:00', '18:00', '19:00', '19:30', '20:00', '20:30', '21:00', '22:00', '23:00'];

/** The days to choose from for a plan: today and the next six, each {date (its midnight, ms), label}. */
export function planDays(now = Date.now()) {
  const today = new Date(now);
  const out = [];
  for (let i = 0; i < 7; i++) {
    const d = new Date(today.getFullYear(), today.getMonth(), today.getDate() + i);
    out.push({ date: d.getTime(), label: i === 0 ? 'Today' : i === 1 ? 'Tomorrow' : `${DAYS[d.getDay()]} ${d.getDate()} ${MONTHS[d.getMonth()]}` });
  }
  return out;
}

/** A day's midnight and "HH:MM" as one time (ms), on this device's clock. */
export function planTimeAt(dayMs, hour) {
  const d = new Date(dayMs);
  const [h, m] = hour.split(':').map(Number);
  return new Date(d.getFullYear(), d.getMonth(), d.getDate(), h, m).getTime();
}

/** One of the own devices, as the settings list it: {title, line}. */
export function deviceText(d) {
  if (d.me) return { title: 'This browser', line: 'A web browser, here' };
  return { title: d.kind === 2 ? 'A web browser' : 'The app on another computer', line: `Device ${String(d.id).slice(0, 6)}` };
}

/**
 * What the window for linking a device says: on the device that has the friends ("giving") or
 * on the new one.
 */
export function linkWords(state, giving, problem = '') {
  switch (state) {
    case 'waiting':
      return giving
        ? 'On the other device: Settings → Friends & chats → Link to my other device, and paste this link. In a browser, the friends panel offers it too. The link works for two minutes.'
        : 'Waiting for the other device…';
    case 'code':
      return giving
        ? 'Does the other device show the same six digits? Only then send: whoever has these digits gets your friends and keys.'
        : 'The other device shows six digits too. If they are the same, confirm there.';
    case 'sending':
      return 'Sending, sealed for the other device only…';
    case 'receiving':
      return 'Your friends are on their way…';
    case 'done':
      return giving ? 'The other device has your friends now. It gets your chats from here on.' : 'This browser has your friends now.';
    case 'failed':
      return problem;
    default:
      return '';
  }
}

/** The title of that window. */
export function linkTitle(state) {
  return state === 'done' ? 'Linked' : state === 'failed' ? 'Not linked' : 'Link a device';
}
