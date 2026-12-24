# Going live from the app

Every player of a session, host or guest, can stream what they see and hear to
Twitch, YouTube, TikTok or any other RTMP or RTMPS service on their own, without OBS,
to several of them at the same time (since 1.4.3): wide as on screen, and upright for
phones. The stream goes straight from the player's computer to the services: no server
of the project carries any of it.

Set up under **Settings → Live streaming**; **Go live** in the stream menu opens a panel
with every place, its state and **Go live**, **Stop** and **Stop all**. While somebody is live, everybody in the session sees a red **LIVE**
tag next to their name, in the app and in the browser.

## Several places at once

Under **Where to** each place has a name, a picture (wide or upright), its stream URL and
its stream key, both as the service shows them; for Twitch and YouTube the URL is known.
*Go live* streams to every place that is on. A place can join, leave and come back while
the others are live; one that is refused or loses its connection does not touch the rest,
and a new key pasted in the panel is tried at once. The same service can be there twice
(YouTube wide and YouTube upright, each with a key of its own).

Each picture is drawn and encoded once, however many places take it; each place has a
connection of its own, so the upload is the sum of them (the settings say how much). The
key comes from the service's own page: the app signs in nowhere for it.

### TikTok

*Add a place → TikTok* leads there in two steps: open TikTok's LIVE page
(<https://livecenter.tiktok.com/producer>), then copy the server URL and the stream key it
shows, one after the other or both together, and press **Paste**; the app tells them apart.
TikTok may give a new key for every stream, so the stream menu's *Go live* says when the
one kept is from another day and has the page's link and *Paste* too.

TikTok decides which accounts may stream from other programs; the others find no key on that
page. Two more ways are named there: TikNova (<https://github.com/Crypto90/TikNova>, a free
program of its own, also from GamerNova.net), which has a stream key generator through
Streamlabs, and TikTok's own program, TikTok LIVE Studio, which needs no key: *Go live →
Preview → Upright* in the stream menu, and that window as a source there.

## The upright picture

1080 × 1920 (or 720 × 1280), at 30 or 60 frames a second, laid out for phones and drawn
beside the wide one, not cut out of it. Three layouts: **Friends** (everybody's webcams
and controllers above, the game below, cut to the part that is chosen), **Whole game**
(all of the game, everybody above) and **Game only**. Webcams, controllers and the viewer
queue's card have a switch each. With *Keep clear of the apps' buttons* faces, alerts and
the queue stay out of where TikTok and YouTube lay their own name, chat and buttons (the
top 150 pixels, the chat from 1180 down in the left 860, and the last 180).

The places of everything are worked out in one file for every app,
`gui/src/qml/scenes/UprightLayout.js` and `web/js/live/uprightlayout.js`, held together by
a test. The stream scenes have an upright form of their own in every look (`docs/stream-scenes.md`,
"Upright"), and a scene changes on both pictures at the same moment. Emotes, entrances and
nameplates show in both.

**Preview** in the Go live panel opens a window for the wide or the upright picture, for
another monitor: the picture as it goes to the encoder, so what a service's own
compression does to it is not in it. It works before going live too.

## Which alert shows where

Under **Settings → Alerts** each kind of alert has its picture once a place takes the
upright one: *Wide*, *Upright* or *Both*. All start on the wide picture, since TikTok's
viewers know nothing of a Twitch raid. An alert is heard where it shows: the alerts'
sounds are mixed for each picture (`alerts/<kind>_where`; `gui/include/alertlanes.h` and
`startNow()` in `web/js/live/alerts.js` say which comes next). One for both comes on both
at the same moment; one picture's alerts never hold up the other's.

## Web pages in the stream (browser sources)

Since 1.4.4, **Settings → Browser sources** puts web pages into the stream, as OBS does with its
Browser Sources: alerts, goals, a chat, a game, whatever has an address of its own. Add one by its
address (**Paste** takes it from the clipboard) and drag it to its place on the wide or the upright
picture above; a corner makes it larger or smaller, a second click takes the page behind it.

- **Shows on:** the wide picture, the upright one, both (with a place on each), or *Only me*: over
  the game on your own screen, for a chat you want to read while your viewers neither see nor hear
  it. *On my screen too* does both.
- **Its sound** is heard in the stream of the pictures it shows on, 0 to 200 %, or not at all.
- **Stays during stream scenes:** normally a page is there with the game; with this it also stays
  over Starting soon, Be right back and the others.
- **Size of the page:** the width and height its maker recommends for OBS. How large it shows is
  another matter, and set on the picture.

Everything can be changed while you are live: *Overlays → Browser sources…* in the stream menu opens
the same page over the game, the pictures on it are then the stream's own, and viewers see each change
at once. Alerts, Stream scenes, Twitch, Twitch elements and Viewer actions stand beside it.

On Windows the pages are drawn by Microsoft Edge WebView2, which Windows 11 has and Windows 10 nearly
always. If it is missing, the page's card says so; Microsoft has it for free
([WebView2 Runtime](https://developer.microsoft.com/microsoft-edge/webview2/)).

On Linux the app brings its own web engine, Qt WebEngine. Its security fixes come with new versions of
the app, later than a browser gets them. When they are more than a year old, the page says up to when they
go: then add only pages you know. What it takes to bring a newer engine is in [later.md](later.md).

A page's address can hold a secret of yours (StreamElements' and others' do). It is hidden in streamer
mode, never written into a log, and shows nowhere in the stream.

**TikNova.** If it runs on the same computer, its overlays are listed by themselves, each with its own
switches and a **Try it**: nothing to copy. That is also the way to TikTok's alerts, goals and chat,
which TikTok gives to no other program directly. TikNova answers only its own computer, so the list is
there in the apps for computers.

## One chat for every platform

Since 1.4.5 everything your viewers write is in one chat, each message with the sign of the platform it comes
from. **Settings → Chat** says how each one comes in:

- **Twitch:** read and write, with the account you log in with under Settings → Twitch.
- **TikTok:** through [TikNova](https://github.com/Crypto90/TikNova) on the same computer (its events at
  `http://127.0.0.1:5000/events`, ports up to 5039): messages, gifts, follows. Only in the apps for computers; TikTok
  itself gives its chat to no other program.
- **YouTube:** not yet. You can stream there; its chat is still read on YouTube's own page.

**On the stream:** the last messages lie over the game on the wide picture (their place and size: Settings → Twitch
elements) and, laid out for it, on the upright one, clear of where TikTok puts its own buttons and chat; there the
chat steps aside while an alert shows. The sign of the platform, gifts, subs and follows between the messages, and
links can be switched each. A message with one of the alerts' *Hidden words* stays off the stream, and so does
whatever begins with `!`, which is meant for bots.

**For you:** *Chat* in the stream menu's Go live opens it. In the app for computers it is a window of its own, for
another monitor; on phones and tablets it lies beside the game, which moves over (under the game while the phone is
held upright). One platform or all; the last gift stays on top. Choose a message to **show it big** on the stream for a
few seconds, to **hide** it there, to send that viewer **the viewer queue's link**, or to copy it; the field below
writes to Twitch. *Try it with test messages* fills it without a single viewer.

**Read out loud** (off until you want it): the device's own voice reads the messages, one after the other, for you and, if
you like, for your viewers; or only the gifts, subs and follows. Commands, links and hidden words are never read, a
message you hide or a moderator deletes stops in the middle, and in a busy chat only the newest few are read. Which voice
it is, the system's own settings say; on Linux it is espeak-ng, which many systems have.

`!join` and the code of the [viewer queue](viewer-queue.md) count in every one of these chats. A YouTube live chat is
not read yet.

## What goes into the stream

- **The wide picture:** the game picture as this player gets it, drawn a second time at
  the stream's size (720p or 1080p, 30 or 60 frames a second), with the display on
  top of it: players, webcams and controllers as arranged under **Overlays & OBS**.
  The display is laid out like the one on screen, in 16:9. The stream never shows
  the stream menu, the chat panel, chat notes, knocks or invites. HDR games are tone
  mapped to ordinary SDR (BT.709).
- **The sound:** the game sound (whatever the volume on this computer), the other
  players' voices as heard here (a player muted here is not heard in the stream
  either) and, if switched on, this player's own microphone while it sends (muted is
  muted in the stream too). Each has its own volume, 0 to 200 %. The others'
  controller presses go in as heard here (Settings → Sound & Wi-Fi → Friends'
  controllers; on the phones the display hands them to the core's mix,
  `CT_LIVE_PRESSES`).

When no new picture arrives in time, the last one is sent again, so the stream keeps
a steady frame rate. A full picture goes out every two seconds, as Twitch wants it.

## Being left out

**Leave me out of their streams** (Settings → Voice & webcam → When others go live; in a
web browser the same row in its **Voice & webcam**) tells the other players' apps to keep
this player out of their streams:

- their voice is not mixed into the stream,
- their webcam is not shown,
- their name and picture are replaced by "Player N", and nothing they wear (controller skin or colour,
  nameplate, entrance) is shown.

It counts for the app's own stream, the [stream scenes](stream-scenes.md) and every page of the OBS overlay
alike, from the moment it is switched on (`gui/src/streampeople.cpp`). The room's chat is never in the app's own
stream; the overlay can show it, and leaves out what such a player writes.

What it cannot cover is a recording of the app's window or of the computer's sound, with OBS or any other
program: that takes what the streamer sees and hears, and there everybody is. Whoever streams that way and has
the overlay on is reminded of it under the players in the stream menu.

A player who is live sees **NOT IN STREAM** on such a player's tile. The choice
travels with the player's other media flags (`kMediaNoStreams`, next to
`kMediaLive` for "live now", in `coplay/include/coplay/protocol.h`). Players and hosts
with an older version ignore both flags: they do not see the LIVE tag, and a choice
made there is not passed on by an older host.

## The stream key

The key is kept in the system's password store, never in the settings file:

| System | Where |
| --- | --- |
| macOS | the login keychain, item "ControlTogether" / `live-stream-key-<place>` (`twitch`, …) |
| Windows | the Credential Manager, `ControlTogether/live-stream-key-<place>` |
| Linux | the Secret Service (GNOME Keyring, KWallet) through libsecret, opened when needed |

Where there is no such store (Linux without libsecret, for example), the key is kept
in memory until the app quits and the settings page says so. The settings file only
notes *that* a key was saved. The key field never shows the key, and the log only
names the server, without path or key. Since macOS builds are signed ad hoc, macOS
may ask once after an update whether the new version may read the key ("Always
Allow" keeps it quiet).

Twitch is reached over TLS (`rtmps://ingest.global-contribute.live-video.net/app`,
Twitch's own choice of the nearest ingest server). The app checks the server's
certificate before it sends the key: against `/etc/ssl/cert.pem` on macOS, the
system's certificate bundle on Linux, the Windows certificate store on Windows.

## Encoders

The picture is encoded as H.264 with the computer's own encoder, the first that
works of:

| System | Encoders, in order |
| --- | --- |
| macOS | VideoToolbox (hardware, falls back to Apple's software encoder) |
| Windows | NVIDIA NVENC, AMD AMF, Media Foundation (Intel and others), Media Foundation in software |
| Linux | NVIDIA NVENC, VAAPI (Intel, AMD), OpenH264 in software |

Cisco's OpenH264 (BSD 2-clause) is what a Linux computer without a usable graphics card has. The arm64 AppImage takes the
system's; the x86_64 one's image has none, so `scripts/build-ffmpeg.sh` builds it from its source, pinned by its checksum
(from 1.4.0; the releases before had no encoder there). The Linux build makes the clips' test videos with it and stops
without it.

The sound is AAC, 160 kbit/s, 48 kHz stereo. Everything goes out as FLV over RTMP or
RTMPS. `PSRPT_LIVE_ENCODER=<name>` forces one encoder, for trying them out.

AMF runs in its low-latency mode: in "transcoding" older cards (seen with a Radeon R9 M395X)
make three B-pictures in a row whatever else is asked, and FFmpeg's FLV writer refuses a
picture shown before it is decoded, so a stream ended at its third picture.

## When the connection is slow or lost

Encoding and sending run on threads of their own. When more than 2.5 seconds wait to
be sent, pictures are left out until the connection catches up ("left out" in the
stream menu); the sound goes on. A lost connection is made again by itself, after 2,
4, 8 and then every 15 seconds, up to 20 times; a server that cannot be reached at
all is given up after three tries, with the reason in the stream menu.

## How it works

- `gui/src/livestream.cpp` (`live::Engine`): one clock; a thread with a video encoder and
  an AAC stream for each picture that is taken; for each place a sender with its own
  connection, reconnecting and numbers. `test/livestream.cpp` runs it against RTMP servers
  of its own.
- `gui/src/livecontroller.cpp` (`Chiaki.live`): the settings, the key, Go live and
  Stop, the list of places (`live/places`), telling the others through the session's media
  flags.
- `gui/src/keystore.cpp`: the system password stores.
- `gui/src/qmlmainwindow.cpp` (`captureLiveFrame`): after the screen got its picture,
  libplacebo draws the same game frame once more into NV12 textures of the stream's
  size, with the display laid over it, and reads them back without waiting.
- `gui/src/qml/StreamView.qml` (live overlay): a second `StreamHud` with
  `broadcast: true`, drawn by Qt into a texture of the stream's size and never shown
  on screen. This needs the Vulkan renderer; with OpenGL the stream shows the game
  alone.
- `gui/src/uprightpicture.cpp`: the upright picture's game, cut or whole over a blurred copy
  of itself, drawn on the graphics card; `gui/src/qml/scenes/UprightStage.qml` is what lies
  over it. `gui/src/livepreview.cpp`: the preview windows.
- `gui/src/websources.cpp` (`Chiaki.sources`): the list of browser sources (`sources/list`), and TikNova's
  overlays (`/api/overlays` on this computer's ports 5000 to 5039, asked only while the settings page is
  open or one of them is on). `gui/src/qml/scenes/WebPages.qml` runs each page once, `WebLayer.qml` shows
  it on every picture it is on. The web engine has a profile of its own, gives no permissions and opens
  no windows, files or dialogs. It is silent itself: `web/js/live/pagesound.js` runs in the page before
  its own scripts, hears what it plays and hands it to `live::Engine::PushPage`, which mixes it into the
  pictures the page shows on. Sound from another site that does not allow it (no CORS) cannot be heard
  that way; the settings then say so. `test/websources.cpp` and `test/webpages.cpp` try all of it.
  Drawn by Qt WebEngine on macOS and Linux (`WebPageEngine.qml`). Qt has none for the Windows build:
  there `gui/src/webpageview_win.cpp` (`WebPageView2.qml`) has WebView2 draw the page into a visual of
  Windows' composition, without a window, and takes its pictures from there.
- `web/js/live/chat.js`: the merged chat, one file for every app: the reader of each platform's messages, what of
  them may show on the stream, `!join`, the message shown big, the test messages. The apps for computers run it in a
  `QJSEngine` (`gui/src/streamchat.cpp`, `gui/src/streamchatjs.qrc`), so it may use nothing of a browser and no newer
  JavaScript than Qt's (`test/web/streamchat.test.mjs` and `test/streamchat.cpp` watch over both).
  `gui/src/chatvoice.cpp` is the voice: macOS' `say`, Windows' SAPI or espeak-ng make a message into sound, which goes
  into the stream's mix and to this computer in pieces, as a browser source's does. (Siri's voices give their sound to
  nobody; a Mac set to one is read to by another voice of its language.) `streamchat-test --say <text> <file.wav>` lets
  you hear it. `gui/src/qml/StreamChatWindow.qml` is the window, `gui/src/qml/scenes/ChatLines.qml` the upright picture's lines.
- `gui/src/voicechat.cpp`: the voices as heard, without whoever asked to be left out,
  and the own microphone, handed to the engine.

## Trying it without Twitch

A local RTMP server is enough:

```
ffmpeg -listen 1 -i rtmp://127.0.0.1:1935/app/test -c copy test.flv
```

Add **Another service** with the address `rtmp://127.0.0.1:1935/app/test` and no
key, join a session (`coplay-sim host` works) and press **Go live**. For testing
without clicking, `PSRPT_LIVE_START=N` goes live four seconds into a session and stops
after N seconds (0: stays live). `coplay-sim host … --no-streams` is a host that asks to be
left out of streams, and its list of guests says which of them is live. `PSRPT_LIVE_CA_FILE` takes the certificates to check
an RTMPS server with, for a test server with a certificate of its own (FFmpeg cannot
listen on RTMPS itself; put a TLS front such as stunnel before the plain listener).

## In the phone, tablet and TV apps

The Android and iOS apps (`mobile/`) go live the same way, from a friend's session, one's own
console or game computer, and while hosting, with the desktop's settings, words and drawings:

- **The pages:** `web/livesettings.html` holds all eight settings pages (Live streaming, Twitch, Chat, Stream
  scenes, Browser sources, Alerts, Twitch elements, Viewer actions); `web/live.html` is the stream's picture over the
  game: the display as broadcast (`web/js/hud.js`), or for the upright picture
  `web/js/live/uprighthud.js` (`live.html?shape=upright`), the Twitch elements, the scene and the alerts,
  drawn by the desktop's own OBS pages (`gui/res/overlay`, copied into the apps when they are built).
  The scenes', alerts', Twitch's and viewer actions' logic is ported to `web/js/live/`; what the
  pages and the apps say to each other is in `web/js/live/bridge.js`.
- **Several places at once** (as "Several places at once" and "The upright picture" above): each
  place has its shape, its key and its own connection, and one can join, stop or get another key
  while the others go on. **Go live** in the stream menu opens the panel with all of them, their
  previews (Wide, Upright; inside the panel, while live) and Stop all.
- **Browser sources** (as "Browser sources" above, the same list): one web view of the system's for each
  page, however many pictures show it, and only while one of them is drawn, between the stream's page
  and the alerts, which have a page of their own then (`web/livealertslayer.html`). A frame in the
  stream's page would not do: many sites refuse to be framed. The page is as wide as it was made for on
  any screen (`web/js/live/pagephone.js`) and says it is a computer's browser. Its sound is taken by the
  same `web/js/live/pagesound.js` into the core's mix (`ct_live_page()`), and played on the device where
  you see it too (`ct_live_pages_here()`). It asks nobody anything (no permissions, dialogs, windows or
  downloads) and reaches nothing of the app; it keeps its data apart from the app's (Android with a
  System WebView of 2024 or newer, iOS 17; before that iOS keeps it until the app is closed). Sound
  that a site does not give away, and the system's reading voice, stay silent, and the settings say so
  at that page. A stream scene covers a page in the stream, not on your own screen, where the game goes
  on. Not there: TikNova's overlays, which answer only on their own computer. Android: the web views are
  on a small screen of their own that nobody sees; what a page draws becomes one picture on the graphics
  chip that every place of it shows. iOS: the web view is on the first picture, a second one gets
  pictures of it, up to 30 a second.
- **The merged chat** (as "One chat for every platform" above) is read by the stream's page, while live, with the same
  `web/js/live/chat.js`. `web/livechat.html` shows it beside the game (`web/js/live/chatwindow.js` draws it): the app
  carries it from one page to the other. `!join` and whether a chat is read go to the core (`ct_host_queue_join()`,
  `ct_session_queue_join()`, and `…_queue_chat()`). The voice is the system's (`LiveVoice.kt`, `LiveVoice.swift`), its
  sound goes through `ct_live_voice()`. Not there: TikTok through TikNova, which answers only on its own
  computer.
- **The core** (`mobile/core/include/ctlive.h`, `src/ctlive.cpp`, `src/ctlive_rtmp.cpp`): the
  stream's sound mix on a steady clock and the sender (FLV over RTMP or RTMPS with OpenSSL, the
  desktop's reconnects and its way of leaving pictures out). The sessions hand it their picture and
  sound themselves. `ctlive-test` streams to an RTMP and RTMPS server of its own; CI also streams a
  real picture and sound to FFmpeg's RTMP server and decodes the result.
- **Android:** for each shape in use a private virtual display of the stream's size feeds an H.264
  encoder (MediaCodec): the game picture, decoded a second time once for both, the shape's live page
  over it; AAC with MediaCodec; the keys in the Android Keystore. `mobile/android/scripts/live-check.sh`
  streams both pictures from the emulator to FFmpeg and checks and decodes what arrived;
  `sources-check.sh` runs it with a browser source on both, and looks for its colours and its tone in
  each (CI runs it).
- **iOS:** the game picture decoded a second time (VideoToolbox) once for both shapes, each shape's
  live page drawn over it at the stream's frame rate, H.264 with VideoToolbox, AAC with AudioToolbox;
  the keys in the keychain. `mobile/ios/scripts/live-check.sh` tries the places' rules and both
  pictures on any Mac, `sources-check.sh` a browser source on both in the simulator (CI runs them).
  Going live while sharing this device's own screen is not possible there (that host runs in the
  broadcast extension).

## Not yet

- Changing the Twitch stream's title and category in the app.
- Tuning for 1080p at 60 frames a second on slower computers.
- An upright picture for OBS (`docs/later.md`).
- Browser guests cannot go live from the page.
