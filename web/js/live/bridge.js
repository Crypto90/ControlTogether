// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Going live in the phone, tablet and TV apps (mobile/): what the two live pages and the app say to
// each other. The desktop app's Live streaming, Twitch, Stream scenes, Alerts, Twitch elements and
// Viewer actions (docs/live-streaming.md, docs/stream-scenes.md, docs/twitch.md), with the desktop's
// own words, settings and drawings:
//
//   live.html          the stream's picture over the game (1920 x 1080 CSS px, clear ground): the
//                      display (js/hud.js as broadcast), the Twitch elements, the scene that is up
//                      and the alerts, drawn by the desktop's own OBS pages (gui/res/overlay, copied
//                      into the app as web/live/obs/ when it is built). The app lays it over the game
//                      picture and encodes both into the stream. It exists while the player is live.
//   livesettings.html  the settings of all eight desktop pages, opened from the app's Settings and from
//                      the session's menu.
//   livechat.html      since 1.4.5: what the viewers write, from every platform, beside the game while live.
//
// The pages post to the app with post() below (iOS: webkit.messageHandlers.ct, Android: CtNative.post)
// and the app calls the functions of window.ctLive. Nothing secret is ever logged by either side.
//
// ---- app -> page (window.ctLive.<name>(...)), both pages
//   settings(object)        every setting of going live, {key: value} with the desktop's keys
//                           ("live/quality", "scenes/channel", "alerts/follow_on", ...), at start and
//                           after every change, wherever it was made
//   status(object)          the stream: {state: "off"|"connecting"|"live"|"reconnecting"|"failed", kbps,
//                           frames, dropped, seconds, reconnects, encoder, error, server, inSession: bool,
//                           keyStore: "the Android Keystore"|"the iOS keychain"|""}, every half second
//                           while it runs and at each change
//   twitchToken(object|null) the Twitch login the app keeps for the page that asked ({type:'secret-get'}):
//                           {access, refresh, expiresAt (ms), login, userId, displayName, scopes: []}
//   http(id, status, body)  the answer to {type:'http'}: status 0 when no answer came; body as text
//   qr(id, svg)             the answer to {type:'qr'}: the QR code as SVG text (the desktop's drawing)
//   picked(id, file|null)   the answer to {type:'pick'}: {ref: "own:<name>", name: "shown name"}
// ---- app -> page, live.html only
//   state(json)             the session's state (mobile/core ct_session_state_json() form; a host's
//                           has the same players, and in "removed" the names of those the host removed)
//   inputs(json), blob(hash, base64, checked), cam(slot, base64 | ''), talking([slots])
//                           as for hud.html (js/hudapp.js), for the display in the stream
//   chat(object)            a message in the room's chat {slot, name, text, own}: the chat sound
//   session(object)         what the session is, for the scenes: {kind: "guest"|"console"|"gc"|"host",
//                           game, justTalk, startedAt (ms since 1970), reconnecting, hostName, ownName,
//                           room: {title, public, browsers, mixText, policyText, freePlaces, maxPlayers,
//                           link (a supporter's own room link, or ""), webPage (the page for browsers)}}
//   scene(id)               the player chose a scene in the app's menu ("game": none)
//   gamePicture(base64)     a still of the game (JPEG, 640 x 360), every few seconds while wanted
// ---- page -> app (post({type, ...}))
//   {type:'ready', page: 'stage'|'settings'|'chat'}
//   {type:'set', key, value}            keep a setting (the app passes it to every live page)
//   {type:'secret', name, value}        keep a secret in the system's store: name "stream-key-twitch",
//                                       "stream-key-custom" or "twitch" (the login as JSON); value ""
//                                       removes it. The app notes "live/<name>_saved" in the settings.
//                                       Stream keys never come back to a page.
//   {type:'secret-get', name:'twitch'}  -> ctLive.twitchToken(...)
//   {type:'http', id, method, url, headers: {}, body}  a request the app makes for the page (no
//                                       Origin, so Twitch's servers answer): only https://id.twitch.tv/
//                                       and https://api.twitch.tv/ -> ctLive.http(id, ...)
//   {type:'open', url}                  opens https://www.twitch.tv/..., https://dashboard.twitch.tv/... or (since
//                                       1.4.3, for a stream key) https://studio.youtube.com/,
//                                       https://livecenter.tiktok.com/producer and
//                                       https://github.com/Crypto90/TikNova/releases/latest in the browser
//   {type:'golive'} / {type:'stoplive'} from the settings page; the app answers with status()
//   {type:'qr', id, text}               -> ctLive.qr(id, svg)
//   {type:'pick', id, kind: 'sound'|'music'|'look'}  the system's file picker; the app copies the
//                                       file into its own storage -> ctLive.picked(id, ...); for 'look'
//                                       the page gets {ref, name} and reads it as /own/<name>
//   {type:'look-install', id, files: {name: base64}}  keeps a checked look pack's files
//                                       (names [a-z0-9._-]); {type:'look-remove', id}
// ---- page -> app, live.html only
//   {type:'scene', id, covers: bool, wantsGamePicture: bool}  the scene up now: covers -> the app
//                                       leaves the game picture out of the stream (the scene is opaque)
//   {type:'sound', src, volume, here: bool}  a sound into the stream now, played out whole after any
//                                       still playing (an alert): src "builtin:<kind>" (web/live/sounds),
//                                       "look:<id>/<file>" or "own:<name>"; volume 0..100 (the desktop's
//                                       curve: (v/100)^2); here: also on this device's speaker
//   {type:'music', src: [..], shuffle, volume}  a scene's music in the stream (src as for sounds, []
//                                       fades out over 1.5 s); a single track loops
//   {type:'viewer', buttons, ms}        a viewer action: these buttons (ct_pad bits) held for ms
//   {type:'twitch-live', login}         live on Twitch and shown in the public room list ("" : not)
// ---- the viewers' chat, since 1.4.5 (docs/live-streaming.md, "One chat for every platform"). live.html reads and keeps
//      it; livechat.html only shows it, so the app carries it from one to the other
//   live.html -> app
//   {type:'queue-chat', reads: bool, twitch}  a chat is read, so "!join CODE" counts there (twitch: the channel's login,
//                                       "" none): for the viewer queue of the room we host or run
//                                       (ct_host_queue_chat, ct_session_queue_chat)
//   {type:'queue-join', from, code, account, login, name, badges}  a viewer typed it: the message as it is to
//                                       ct_host_queue_join or ct_session_queue_join
//   {type:'chat', messages, counts, big, link, platforms}  while watched, at each change (ten times a second at most):
//                                       the last 200 messages, one more count per platform, the key of the message
//                                       shown big, the queue's link, and how each platform is
//                                       {id, name, state: "off"|"connecting"|"on", line, writes}
//                                       -> livechat.html's ctLive.chatNow(it)
//   {type:'chat-sent', problem}         what was written went out ("") or why not -> ctLive.chatSent(problem)
//   {type:'voice', text, volume: 0..100, stream: bool}  read out loud, here and (stream) for the viewers; "" leaves off
//   app -> live.html
//   voiceDone(problem)                  it was heard to its end, or why this device cannot ("" fine)
//   chatDo({do: 'watch', on})           livechat.html is there, or gone
//   chatDo({do: 'big', key})  {do: 'hide', key, on}  {do: 'send', text}  {do: 'test'}   as livechat.html asks with
//                                       {type:'chat-do', do, ...}: the message as it is
//   livechat.html -> app
//   {type:'chat-typing', on: bool}      something is written there: keys and controller are not the game's meanwhile
//   {type:'copy', text}                 a message for the clipboard
//   {type:'chat-settings'}              the settings at #chat
//   {type:'close'}                      it goes
//   livesettings.html -> app
//   {type:'chat-open'}                  "Open the chat" on its page Chat (only while live): the settings give way to it
// ---- the companion, since 1.4.6 (docs/companion.md): companion.js says its messages, both ways
//   app -> live.html   companion({do:'watch', on}), companion({do:'press', press, what, with})
//   live.html -> app   {type:'companion', parts, can, messages}, {type:'companion-done', press, error}
//
// ---- what the app serves under the pages' own address, besides the bundled web/ files
//   /fonts/<file>                       web/fonts/<file>
//   /twitch/<name>.svg                  web/live/obs/twitch/<name>.svg (gui/res/twitch)
//   /scene/logo.svg                     web/img/logo.svg (the app's real icon)
//   /sounds/<kind>.flac                 web/live/sounds/<kind>.flac (gui/res/sounds)
//   /look/<id>/<file>                   a look pack's file, kept by {type:'look-install'}
//   /scene/look/background/<id>/<file>  the same (scene.js knows a look's picture by this start)
//   /own/<name>                         a file of the player's own ({type:'pick'})
//   (ids and names: [A-Za-z0-9._-], 1 to 80 characters, never "..")
//
// ---- settings the app reads itself (with these defaults, the desktop's)
//   live/service "twitch" | "custom"; live/server ""; live/quality "720p30" ("720p60", "1080p30",
//   "1080p60"); live/video_kbps 0 (0: what the quality calls for: 3000, 4500, 4500, 6000);
//   live/overlays true; live/voices true; live/own_mic true; live/game_level 100;
//   live/voices_level 100; live/mic_level 100; scenes/look "". Leave me out of their streams is the
//   apps' own Voice & webcam setting ("no_streams"), not one of these.
//
// ---- added by the pages' side (compatible: an app that does not know them loses nothing else)
//   page -> app
//   {type:'sound', ..., stream: bool}   stream false: only here (the chat sound when "Also on stream" is
//                                       off, a Test or a slider in the settings); default true
//   {type:'sound', ..., on: 'wide'|'upright'|'both'}  since 1.4.3: which picture's places hear it (an alert is
//                                       heard where it shows); left out or "both": all of them
//   {type:'music', src, fallback, shuffle, volume}  fallback: the scene's own track (builtin:music-<scene>
//                                       or the look's) when none of the player's files can be played
//   {type:'viewer', buttons, l2, r2, lx, ly, rx, ry, ms}  the whole controller state of the action (the
//                                       sticks and triggers as ct_pad has them) held for ms over the
//                                       player's own; ms 0 with nothing pressed lets go at once
//   {type:'want', inputs}               live.html, as hud.html: everybody's inputs are wanted for the
//                                       display in the stream (the app asks while either page wants them)
//   {type:'scene', ..., chosen}         the scene chosen in the menu (shown may be "difficulties" by itself)
//   {type:'alerts', current: {kind, label, name} | null, waiting, paused, next: [..],
//    actions: {enabled, last, status}}  live.html: what the session's menu shows under Alerts
//   {type:'alert-test', kind}           a Test in the settings page: the app passes it on to live.html
//                                       (ctLive.alertTest) so it shows in the stream too
//   {type:'close'}                      the settings page's Done
//   app -> live.html
//   view({width, height})               the size of the display on the device's screen (CSS px): the
//                                       stream lays it out as tall (the desktop's liveCanvas); 720 if never told
//   alerts(command)                     the session's menu: "pause", "resume", "skip", "clear", "stopActions"
//   alertTest(kind)                     a Test from the settings page
//   restartCountdown()                  Starting soon's countdown from the start (the menu's Restart countdown)
//   lobby(layout, slot)                 the lobby's layout: "grid", "talker" or "one" (slot: who is big, -1: who talks)
//   settings the pages use that the desktop has elsewhere
//   live/supporter                      the app sets it true while a valid supporter key is set: the
//                                       scenes' app name may be hidden (scenes/show_brand)
//   scenes/installed_looks              {id: look} of the look packs installed (see js/live/stage.js look())
//   twitch/login, twitch/user_id        set by the pages once Twitch took the login (as the desktop's)
//   sounds: "builtin:<name>" is web/live/sounds/<name>.flac: the alerts' kinds (follow, subscribe, resub,
//   giftsubs, bits, raid, channelpoints, hypetrain, poll, prediction, goal, charity, shoutout, adbreak,
//   chat) and the scenes' music (music-starting, music-brb, music-ending)
//
// ---- the stream scenes' looks (js/live/lookpacks.js, lookstore.js, lookcards.js; mobile/core ctlooks.h),
//   added by the looks' side, for live.html, livesettings.html and looknotice.html alike:
//   page -> app
//   {type:'look-call', id, name, args}  answered with ctLive.lookDone(id, result | null):
//     refresh {}                 lists the installed looks into scenes/installed_looks ({id: meta} as
//                                ct_looks_installed() gives it; js/live/lookpacks.js installedLook()
//                                makes what the scenes and alerts use of it) and this installation's
//                                proofs into looks/proven ([ids]) and looks/proofs_needed (bool), each
//                                only when it changed -> {inSession}
//     state {}                   -> {inSession}: a session runs (nothing installs by itself then)
//     list {}                    GET the looks server's list (?v=1) -> {status, text} or {status: 0, error}
//     install {id, owned}        one of the project's looks: POST action=get with the owner token
//                                (owned: a code redeemed here covers it) or the valid supporter key, at
//                                most 40 MB, checked and installed by the core (expect_id = id)
//                                -> {ok: true} or {ok: false, needsKey | status, text | error}
//     installFile {ref}          "own:<name>" picked with {type:'pick', kind:'look'}: checked, installed,
//                                and the picked copy deleted -> {ok, id} or {ok: false, error}
//     remove {id}                -> {ok}
//     preview {id, version}      the server's picture of a look (?v=1&preview=<id>), kept by the app
//                                and then served as /look/-preview/<id> -> {ok}
//     skinFile {id, version}     a controller skin's file, as looks.html's skinFile -> {ok, data}
//     shape {}                   -> {shape: the Controller shape chosen ("" Automatic), held: [kinds]}
//   {type:'look-open-skins'}     Settings › Controller skins at Bought on Ko-fi (Redeem a code)
//   {type:'look-install'} and {type:'look-remove'} above are not used by the pages: installs go
//   through look-call, so that a pack's bytes never pass through a page.
//   looknotice.html only (the app keeps it loaded, hidden, and lays it over the start screen):
//   {type:'ready', page:'notice'}, {type:'set', key, value} as above; {type:'look-notice-want', id}
//   a notice waits ("" none): the app answers ctLive.lookNoticeOpen() once it may show (start screen,
//   no session, no other question, intro or page), checking every 2 seconds; {type:'look-notice-close'};
//   {type:'look-see'} opens livesettings.html#looks (Stream scenes at Look).
//   app -> page: settings(all) as above (looknotice.html too), lookDone(id, result), lookNoticeOpen()
//   served: /look/-preview/<id> (a look id never starts with "-"); /look/<id>/<file> never pack.json
//   settings the pages keep (the desktop's keys): looks/redeemed, looks/tried, looks/noticed,
//   looks/arrived, looks/by_themselves ([ids], the last 200), looks/tell_me (false), looks/auto_install
//   (true); looks/proven, looks/proofs_needed and scenes/installed_looks are the app's.
//
// ---- several places at once, and the upright picture for phones (since 1.4.3)
//   live.html                   the wide picture, 1920 x 1080: makes things happen ("leads"): scenes, alerts, Twitch,
//                               viewer actions, music (js/live/lead.js)
//   live.html?shape=upright     the upright one, 1080 x 1920, alone in a stream without a wide place: leads as well
//   live.html?shape=upright&follow=1 (or ?follow=1)  the second picture of a stream that has both: draws what the
//                               leading page says (js/live/follow.js) and posts only ready, want, upright-game and
//                               the look-* asks. The app opens one page per picture that is wanted.
//   app -> the leading page     mirrorWanted(bool): a following page is there (say it again when it was loaded anew)
//                               and, as before, chat, scene, restartCountdown, lobby, alerts, alertTest, twitchToken:
//                               to the leading page alone
//   app -> both pages           settings, status, state, inputs, blob, cam, talking, session, gamePicture, view, and
//     emote(json)               somebody's emote {slot, id, pack, index}, as for hud.html
//   the leading page -> app -> the following page
//     {type:'mirror', kind: 'scene'|'alerts'|'twitch', data}  what its frames show (text): the app calls
//                               ctLive.mirror(kind, data) in the other page, unread
//   an upright page -> app
//     {type:'upright-game', x, y, w, h, whole, blurred, zoom, fx, fy}  where the app draws the game, 0..1 of the
//                               picture, at start and at each change. Not whole: cut to the place's shape, zoom 1..2,
//                               fx, fy: the middle of the part that shows, held inside the game (Cut() in
//                               gui/src/uprightpicture.cpp, uprightCut() in js/live/uprighthud.js). blurred: the same picture under
//                               all of it, cut to fill, blurred and at 42 % of its light. The game stays under the
//                               page; a scene (covers) leaves it out as in the wide picture
//   livesettings.html
//     {type:'secret', name: 'stream-key-<id>', value}  a place's key; the app notes "live/stream-key-<id>_saved" (bool)
//                               and "live/stream-key-<id>_at" (ms since 1970)
//     {type:'paste', id, kind: 'key'|'url'|'any'}  Paste beside a field: the app reads the clipboard at that press ->
//                               ctLive.pasted(id, kind, note): a key was kept (it never comes to the page), or, for
//                               'url', set as the place's server; note: what was wrong with it, "" for nothing. 'any'
//                               (TikTok's setup): whichever of the two was copied, or both at once, as copied() in
//                               js/live/places.js tells them apart; neither: "What you copied is neither the server
//                               URL nor the stream key."
//     {type:'place-retry', id}  a place that failed or is off while the others are live: try it (again)
//   status(object)              has more: where ("Twitch and TikTok"), places: {id: {state ("off"|"missing"|
//                               "connecting"|"live"|"reconnecting"|"failed"), error, kbps, seconds, dropped, reconnects}},
//                               streamerMode (bool): the stream URLs are hidden unless somebody types in them
//   served: /live/preview/{game,nova,mika,leo,ava}.jpg, what the settings' preview shows
//                               (gui/src/qml/scenes/preview, copied at build time)
//   settings the app reads as well
//     live/places               the places as JSON text: [{id, service: "twitch"|"youtube"|"tiktok"|"other", name, on,
//                               shape: "wide"|"upright", server}]; "" : the app makes it once from live/service,
//                               live/server and the kept key, and writes it back
//     live/upright_quality "1080p30" ("720p30", "1080p60"); live/upright_kbps 0 (0: 2500, 4000, 6000)
//     the pages' own: live/upright_layout "friends" ("whole", "game"), live/upright_webcams, _controllers, _queue,
//     _clear (true), live/upright_x, _y 50, live/upright_zoom 100; looks/upright {look id: {x, top}},
//     alerts/<kind>_where "wide" ("upright", "both"): the picture an alert shows on, once live/places has an upright one
//
// ---- browser sources: web pages in the stream (since 1.4.4; js/live/sources.js has their rules)
//   Each page runs in a web view of its own, never in one of these pages: many refuse to be framed, and what they say
//   must not reach the app. The app makes one per source that is on a picture that is drawn (the stream's wide and
//   upright, this device's screen, the settings' pictures), at its own size with a clear ground, puts
//   js/live/pagesound.js into every frame of it before its own scripts, and draws it over live.html's picture; the only
//   thing it hears of a page is that script's messages (its sound, taken apart by mobile/core ctlive.h, ct_live_page).
//   Their addresses can hold a secret: never in a log.
//   livesettings.html -> app
//     {type:'sources-look', on}  the settings show (or no longer show) the pictures with the pages on them: until then
//                               those of a picture the stream does not draw run for them, silent
//     {type:'source-reload', id}  loads it again; for 20 s it is heard here, also where the stream does not run it
//     {type:'paste', id, kind: 'source'}  -> ctLive.pasted(id, 'source', '', text): what was copied, for the page to judge
//                               (id "": a new source)
//   app -> livesettings.html
//     sources({id: {state: ""|"loading"|"ready"|"failed", note, deaf: ""|"site"|"speech"|"old", title}})  how they go, at each
//                               change. deaf: some of its sound cannot be had, because of its site, because it is the
//                               system's voice reading aloud, or because this device's web view is too old
//     sourceShot(id, base64, type)  a small picture of it as it runs, see-through where it is, about once a second while
//                               they are looked at
//     streamShot(picture, base64)  the stream's own picture (JPEG) twice a second while it is drawn, "" when it no longer is
//   the alerts lie over the web pages: while a picture has one, they are drawn by a page of their own
//     livealertslayer.html, ?shape=upright  posts ready ('alerts-layer') alone
//     app -> live.html          alertsApart(bool): the layer of this picture is ready (or goes)
//     live.html -> app -> layer {type:'alerts-layer', up, data, at}: the app calls ctLive.alertsLayer(data, at), unread;
//                               up: a card shows (it needs a moment to go after that)
//   settings the app reads as well
//     sources/list              the sources as the desktop keeps them, JSON text: [{id, address, on, where: "wide"|
//                               "upright"|"both"|"screen", screen, page: [w, h], wide: [x, y, w, h], upright: [x, y, w,
//                               h], sound, volume: 0..200, scenes, name, title}]; later ones lie on top. "screen" and
//                               screen: over the game on this device, at the wide picture's place
//
// ---- frames: live.html and livesettings.html hold livescene.html, livealerts.html and livetwitch.html,
//   the desktop's OBS pages copied at build time into web/live/obs/: gui/res/overlay/{scene,alerts,
//   twitch}.{js,css}, gui/src/qml/scenes/AlertMotion.js as alertmotion.js, gui/res/twitch/*.svg into
//   web/live/obs/twitch/; and gui/res/sounds/*.flac (not intro.flac) into web/live/sounds/.

/** Sends a message to the app. */
export function post(message) {
  if (typeof window === 'undefined') return;
  if (window.webkit && window.webkit.messageHandlers && window.webkit.messageHandlers.ct) {
    window.webkit.messageHandlers.ct.postMessage(message);
  } else if (window.CtNative) {
    window.CtNative.post(JSON.stringify(message));
  }
}

const handlers = new Map(); // name -> [fn]
const pending = new Map(); // id -> resolve
let nextId = 1;

/** What the app calls: window.ctLive.<name>(...) reaches every function registered with on(name). */
const root = typeof window !== 'undefined' ? window : globalThis;
root.ctLive = new Proxy({}, {
  get(_, name) {
    return (...args) => {
      for (const fn of handlers.get(name) || []) {
        try { fn(...args); } catch (e) { console.error(`ctLive.${String(name)}:`, e && e.message); }
      }
    };
  },
});

export function on(name, fn) {
  if (!handlers.has(name)) handlers.set(name, []);
  handlers.get(name).push(fn);
}

function answered(kind) {
  on(kind, (id, ...rest) => {
    const resolve = pending.get(`${kind}:${id}`);
    if (!resolve) return;
    pending.delete(`${kind}:${id}`);
    resolve(rest);
  });
}
answered('http');
answered('qr');
answered('picked');

function ask(kind, message, timeoutMs) {
  const id = nextId++;
  return new Promise((resolve) => {
    pending.set(`${kind}:${id}`, resolve);
    post(Object.assign({ type: kind, id }, message));
    if (timeoutMs) {
      setTimeout(() => {
        if (pending.delete(`${kind}:${id}`)) resolve(null);
      }, timeoutMs);
    }
  });
}

/** A request through the app (Twitch's servers): resolves {status, body}; status 0 when none came. */
export async function http(method, url, headers = {}, body = '') {
  const r = await ask('http', { method, url, headers, body }, 30000);
  if (!r) return { status: 0, body: '' };
  return { status: r[0] | 0, body: r[1] || '' };
}

/** The QR code of `text` as SVG text, or '' . */
export async function qr(text) {
  const r = await ask('qr', { text }, 5000);
  return (r && r[0]) || '';
}

/** The system's file picker: resolves {ref, name} or null. */
export async function pick(kind) {
  const r = await ask('pick', { kind }, 0);
  return (r && r[0]) || null;
}
