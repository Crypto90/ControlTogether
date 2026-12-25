# Twitch: alerts and elements

With a Twitch login the app hears what happens on the player's channel and shows it on the
stream: **alerts** (a card for each follow, sub, cheer, raid, …) and **Twitch elements**
(latest follower, goals, poll, chat, … on the game picture). Designs: the "Stream scenes"
canvas, sections "Alerts" and "Twitch elements". Everything shows in the app's own live
stream ([live streaming](live-streaming.md)) and in OBS alike.

## Logging in

**Settings → Twitch** → **Log in with Twitch** shows a code; the player confirms it on
twitch.tv/activate (OAuth device code flow, the app is a public client without a secret).
The app never sees the password. The tokens are kept in the system's password store
(`keystore.h`), the settings only note who is logged in. Every build carries the
project's id at Twitch (a public client, `PSRPT_TWITCH_CLIENT_ID` in `gui/CMakeLists.txt`); a fork
can register its own app at dev.twitch.tv (client type Public) and set its id there.

What the app asks for: reading follows, subs, bits, channel points, hype trains, polls,
predictions, goals, charity, shoutouts, ad schedule and chat (`user:read:chat`), and
managing its own channel point rewards (for viewer actions, later). It never writes in
the chat.

Events come over Twitch's EventSub WebSocket (`gui/src/twitch.cpp`, own RFC 6455 client in
`websocketclient.cpp`), with keepalive, Twitch's own reconnect and a new connection with
backoff when it drops. The login is checked before every new connection and once an hour, as
Twitch asks. An access token that ran out is renewed once for everything that waits for it, and
only Twitch's own no to that ends the login: without a network, or while Twitch has a problem,
it stays and is tried again later. Kinds of events that Twitch could not give at that moment are
asked for again; until then the page Twitch in the settings names them.

A few things come from Twitch's API instead: viewers and the stream's
start (about once a minute, only while those elements are on), the next ad, running goals,
polls, predictions and charity campaigns at the start, the bits leaderboard of all time.
Nothing passes through a server of ours.

## In the public room list

**Show my stream in the room list** (Settings → Twitch, off by default): while the channel is
live (EventSub `stream.online` / `stream.offline`), the player's login goes with the public
room: the host's directly, a guest's in its Ping to the host (after the battery, read only by
hosts that know it), and the room carries them all, the host first (`twitch=a,b` in the
announcement, see `server/rooms/README.md`). The app's Join
dialog and the page for browsers then show **On Twitch** and **Watch on Twitch**, and the
filter **Only rooms streaming on Twitch**. The list takes only logins (3 to 25 of `a-z0-9_`)
and returns only those; both clients check it again and build `https://www.twitch.tv/<login>`
themselves, so no other link can get into a public list. The "Live" tag on a room's picture
is something else: it means the room shares a live picture of the game.

## Viewer actions

**Settings → Viewer actions** (`gui/src/vieweractions.cpp`), off until switched on. An action is a
button or stick direction held for a moment (100 ms to 2 s) and a trigger: channel points, bits
(the action with the highest minimum reached), a sub, a follow or a raid. A channel point action is
a custom reward that the app creates on the channel (Helix `channel_points/custom_rewards`, so only
the app's own client can change it), keeps up to date and switches off while viewer actions are
off. A redemption is marked `FULFILLED` once pressed, or `CANCELED` (points back) when it cannot
run: off, no game, more than the limit per minute, or Stop all. The press goes into its own
controller state on top of the player's (`StreamSession::SetViewerInput`), so it reaches the
console like the player's own controller; in "one at a time" it counts only while that player is
in control.

## Alerts

`gui/src/livealerts.cpp` (`Chiaki.alerts`): follow, sub, resub, gift subs, bits, raid,
channel points, hype train, poll, prediction, goal, charity, shoutout, ad break. One after
the other, never two at once, with "N more coming up" (at most 50 waiting). Each kind:
switch, sound (the app's, none, or an own file), volume, time on screen, minimum (gift
subs, bits, raid viewers, charity amount), **Test** (also heard here). On top: one level
and a switch for all sounds; **Wait during Be right back**; hidden words.

- **Cards**: every alert is its kind's own tall card of "All alerts", with its emblem and
  colour, 440 px wide. One with something to read (a resub's or a cheer's message, a
  reward's text) shows the viewer's initial with the kind's emblem as a badge, the tier as a
  chip, a resub's months as bars and the words in a bubble below, up to five lines
  (`gui/src/qml/scenes/StreamAlert.qml`, for OBS `gui/res/overlay/alerts.js`,
  `http://localhost:9412/alerts`).
- **A look dresses them**: the look of the stream scenes (**Settings → Stream scenes →
  Look**) gives the cards its colours and may bring its own alert sounds, how cards come and
  go and what flies around them, in the app's stream and in OBS alike (see
  [stream scenes](stream-scenes.md), "Alerts in a look").
- **Sounds**: `gui/res/sounds/*.flac`, made by `scripts/sounds/make_alert_sounds.py` (see
  `gui/res/sounds/NOTICE.md`). Decoded with FFmpeg (`sounddecoder.cpp`) into the stream's
  mix, played here with Qt Multimedia when the alerts show on this screen too or for a Test
  or a slider. The OBS page plays them itself (`/alerts/sound/<kind>`, by kind only) at the
  level the app sends; tick "Control audio via OBS". "The app's" sound is the look's where
  the look in use brings one.
- **Chat sound**: a soft sound for new messages in Twitch's chat and the room's chat, never
  for one's own, at most one every 1.5 s. On by default, here only; **Also on stream** (off
  by default) puts it into the stream and the OBS alerts page.
- **Viewers' text** (names, messages, rewards, poll questions) is plain text everywhere:
  control characters removed, cut short, hidden words replaced by `*`. Pictures of viewers
  are only loaded from Twitch's own image servers (`static-cdn.jtvnw.net`).

## Twitch elements

`gui/src/twitchelements.cpp` (`Chiaki.twitchElements`), 19 elements in four groups:

| Group | Elements |
| --- | --- |
| Latest | follower, subscriber (tier, months), gift subs, bits, raid, redemption |
| Counters | top cheerer (this stream or all time), this stream (followers, subs, bits), viewers, uptime |
| Live events | follower goal, sub goal, hype train, poll, prediction, charity, ad break (only while they run) |
| All at once | recent events (one line), Twitch chat |

Each has a switch, a place and a size (`twitch_elements/<id>_show`, `_x`, `_y`, `_scale`).
Places are fractions of a 1920 × 1080 picture (32 from the edges), saved once and used
everywhere: on the game picture (`gui/src/qml/scenes/TwitchLayer.qml` inside `StreamHud.qml`,
so also in the app's own stream) and on the OBS overlay page (`gui/res/overlay/twitch.js`).
They are dragged on the game picture (stream menu → Overlays → Arrange, with lines that catch
the edges of the others) or in the browser (`?edit=1`, which posts to `/layout?tw_<id>_x=…`).
The first places (`kElements`, the same in `web/js/live/elements.js`) keep clear of the OBS
overlay's own cards, the players along the top left and the console's controller at the bottom
left: a column on the right, chat and hype train on the left between them, the goals and charity
in the lower middle, 30 px apart for the arrange view's labels. The recent events (a line across
the whole bottom) start switched off. On the OBS page the players' cards and the elements are one
1920 × 1080 picture scaled into the browser source, and the arrange view draws that picture into a
window of any size with bars around it; a source with `?show=` keeps its cards at their own size
and has the elements only with `?show=…,twitch`.
The look is the overlay's: on the game picture the display's, in OBS the overlay's.

"Latest" ones are remembered across streams (`twitch_latest/*`); this stream's counts start
anew with each stream. They show while the player is live (on Twitch, or with the app's own
stream). While arranging, an element without data shows made-up data, a "latest" one without
data an empty dashed place. Chat messages a moderator deletes, and those of a banned viewer,
go from the chat element too. Since 1.4.5 the chat element shows the chat of every platform
([one chat for every platform](live-streaming.md#one-chat-for-every-platform)).

## OBS layout

**Settings → Twitch elements → Export for OBS** writes an OBS scene collection (JSON, OBS:
Scene Collection → Import; `LiveScenes::exportObs`): "Game with overlay" (the app's window as
OBS captures it on each system, on macOS also its sound; the overlay page; the alerts) and
one scene for each stream scene with the alerts on top, all Browser Sources of the overlay
server at 1920 × 1080. OBS may ask once which window to capture. The window and its sound have
everybody in them, also who asked to be [left out of streams](live-streaming.md#being-left-out).

## Testing without Twitch

`PSRPT_TWITCH_API_URL`, `PSRPT_TWITCH_EVENTSUB_URL` and `PSRPT_TWITCH_ID_URL` point the app
at a stand-in; `PSRPT_TWITCH_TEST_TOKEN`, `PSRPT_TWITCH_TEST_USER` and
`PSRPT_TWITCH_TEST_LOGIN` log in without Twitch.

`build/gui/twitch-test` (`test/twitch.cpp`) runs the login and the event connection against such a
stand-in in its own process; `test/web/twitch.test.mjs` does the same for the apps for phones.
