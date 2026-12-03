# Joining from a web browser

A friend without the app opens a link, plugs in a controller and plays along.
This note says how that works, what it needs, and where it ends.

Decided on 2026-11-20, like for the app itself: **nothing of a session passes
through a server.** The browser connects to the host's computer directly. A
server only helps the two find each other.

## The short version

- The host's app prints a link, the **Web browser** invite:
  `https://<page>/#<key>`. The page is a folder of static files (`web/` in this
  repository). The key is the session's key, the same one the app's invites
  carry.
- After the key the link says who invites, so that the page can say "Crypto90
  invites you to play" before joining: `#<key>?n=Crypto90&c=ps5` (the host's
  name as set in the app, at most 32 characters, and the console: `ps5`, `ps4`,
  `pc` or `xbox`). Like the key it stays behind the `#`, which a browser never
  sends to a server or a chat app's preview. The page and the app's Join read
  it as words only (no control characters, shown as text); pages and apps
  up to 0.8.0 skip it, which is why it follows a `?` and not a `&`.
- The page and the host each leave a sealed note at the **meeting point** (the
  one that lets the app join without a forwarded port, see
  [nat-traversal.md](nat-traversal.md)) and then connect to each other with
  **WebRTC**: a direct, encrypted connection that browsers bring along.
- Over that connection the page speaks the app's own protocol. To the host a
  browser guest is a guest like any other: it shows up in the player list (with
  a small "WEB" mark), its controller is merged with everybody's, it hears and
  is heard, it reads and writes in the chat.

## What works and what does not

| In a browser | |
| --- | --- |
| Game picture and sound | yes (WebCodecs; H.264, and H.265 where the browser has it) |
| Controller | yes, through the Gamepad API |
| Keyboard and mouse as a controller | yes, as in the app: **Keyboard & mouse** is the app's settings page of that name, row for row (the mouse aims with the same speeds, acceleration curve, dead zone and smoothing; every key and mouse button can be set; **Try it here**), **Mouse aims** is in the stream menu and F8 catches the mouse and lets it go. The same conversion as the app's, checked against it. Esc stays the browser's: it always gives the mouse back |
| The mouse as the touchpad | yes, as in the app: dragging on the picture swipes, another mouse button presses it |
| Voice & webcam settings | yes: **Voice & webcam** under "You join as" and in the stream menu is the app's settings page of that name: taking part in the voice chat, starting muted, the others' volume (up to 200 %), the microphone (chosen there where the browser lists its devices) with its meter and mark, the chime (left, right, both), the camera, the webcam's size and picture, **On when a session starts**, the others' webcams, and "Leave me out of their streams" (in the app on the same page) |
| Controller settings | yes: **Controllers** under "You join as" and in the stream menu's **Controller** list is the app's settings page of that name: the controllers the browser sees, **Teach a controller its buttons** (kept in the browser, for each controller), **Buttons by position**, **Rumble strength** (the app's six steps), and **Touchpad from the D-pad** with its step and its buttons |
| General settings | the parts of the app's **General** page a browser has: **Notifications** with **Show the words in notifications** (the app's rows and words; see "Friends" below), **Closing the stream** (Ask me, or Leave it on: the console's sleep is not asked about), **Reconnect by itself**, and **Stream menu on the controller** with up to four buttons |
| Friends | as in the app (docs/friends.md, "Web only"): the same panel, chats, ⋯ menu in the same order, the same rows ("@" for a mention, up to 99+, a bell crossed out after a muted chat's name, "Muted until 21:30" under it in the chat), Reply only where one can still write. **Notifications** while the page is open but not in front name who wrote and where and open that chat on a click; while it is closed they come by push and say who and where, not what (a browser has to open the messages first), and never while the player is Busy. During a session they show on the game picture instead, as in the app. The join field takes a friend link too, as the app's Join field does. A browser cannot host, so "Friends can join my sessions" and "Invite to my session" are the app's |
| The controller outside the game | as in the app: the D-pad or the left stick move through the page before joining, its windows, the question when leaving and the card when a session has ended; Cross presses, Circle goes back, Options joins |
| Without a controller, on a phone or tablet | controls on the screen; the picture is the touchpad |
| Rumble | where the browser has it (Chrome, Edge, Safari) |
| The game's haptics | as rumble, as strong as **Rumble strength** says (Controllers, or the stream menu's Controller list, the same in the app); a browser cannot play a DualSense's haptics |
| Voice chat | yes, both ways |
| Text chat | yes, with emoji, reactions to messages, the readers' pictures under the last message they read, replies, `@` mentions and deleting one's own messages for everybody; the previews of links the others post show, but a link posted from a browser gets none: a page cannot open other sites, and the host's app does not open links for browser guests on purpose (anybody in a public room could make it open addresses in the host's own network) |
| Just talk (no game) | yes: the lobby, as in the app (everybody as tiles, Grid / Who talks / One person, a click shows somebody big), in the app's own look; the stream menu's **Lobby** switch gives the plain "Just talking" screen |
| Webcams | the others' and the own |
| Player pictures | shown, and a browser guest can choose one of its own |
| The display on the game picture, the stream menu, chat, options | the app's, see below |
| Controller only (no picture and sound) | yes, like in the app |
| Putting the console to rest when leaving | asked like in the app, in the same box (**Rest mode**, **Leave it on**; the ×, Escape and Circle stay), where the host lets the last one out decide and nobody else is left, unless General → Closing the stream says Leave it on; the controller answers it too |
| Public rooms | the list, searched and filtered like in the app, on the page opened without an invite |
| Waiting at the door | yes, when the host lets each player in: as in the app, the room's card says "Knocking…", the rest of the page stays to look around, and Cancel stops it, also while the browser still asks for the microphone |
| Touchpad, motion sensors, adaptive triggers, light bar | with a DualSense the browser opens directly (WebHID: Chrome and Edge); new and little tested |
| A host's forwarded port | a second one, for browsers (see "Routers" below) |

Browsers: a current Chrome, Edge, Firefox or Safari. The page says what is
missing if a browser cannot do something. Without WebCodecs it still lets a
guest join with the controller only, which is all somebody in front of the
host's TV needs.

**H.265.** A PS5 streams H.265 unless the host changes it. Chrome, Edge and
Safari decode it where the computer has a hardware decoder, which is most of
them; Firefox on fewer. A guest whose browser cannot is told so, and the host
can switch to H.264 (Settings → Stream quality).

**Delay.** Measured on one machine the way through WebRTC adds about a
millisecond in each direction. What a browser adds on top is its decoder and
its drawing, which wait for the screen's next refresh: a frame or so more than
the app.

## The same as the app

What the page offers is meant to work, look and read like the app: the same
things in the same places with the same words, ranges and starting values, so
that nobody learns it twice. Whoever adds something to the page takes it from
the app's sources (the QML of the page or menu in question, `controls/Theme.qml`
for colours and sizes) instead of designing it anew, and checks it against the
app: logic against numbers made by the app's own code (`test/web/keypad-vectors.json`,
`test/web/chime-vectors.json`), looks side by side with the app's page.

Where a browser cannot do what the app does, the page says so at that place.
Today that is: Esc always gives the mouse back and leaves full screen, so it
cannot be a button of the controller; the mouse can only be caught right after a
click or a key press; the speakers are chosen in the browser or the system, not
on the page, and microphones and cameras have names in its lists only once the
browser was allowed one of them; a controller is read only while the page is in
front, and a DualSense's haptics become rumble; going live, stream scenes and
alerts, the renderer's other quality presets and the display settings are the
app's only (the stream menu's **Overlays** list says so); and nothing that needs the app to host.

## On the game picture: the app's own

What lies on the game picture in a browser is made to look and behave like the
app, piece by piece, from the app's own sources:

- **The display** (`gui/src/qml/StreamHud.qml`): players, webcams, everybody's
  controller and the controller the console gets, each with a switch, a place
  and a size. The same seven presets, the same styles (no boxes, glass boxes,
  dark boxes), the same controller colours drawn with the same pictures
  (`web/pad/`, copied from `gui/res/overlay/cryptopad`). Arranging works the
  same way: drag an element, change its size with the buttons above it or the
  mouse wheel, Escape or **Done** to finish. Notes when somebody joins or
  leaves, and new chat messages for a few seconds.
- **The stream menu** (`StreamMenuContent.qml`, `PlayTogetherBar.qml`): the
  connection, voice chat and webcam, everybody as tiles (a click mutes a
  player for oneself), sound, picture (fit, zoom, stretch) and the presets of
  the display. It opens with **Ctrl+O** (**⌘O** on a Mac), with the
  controller's buttons of General → **Stream menu on the controller**
  (**L1+R1+L3+R3** unless they were changed; as in the app, it opens when they
  are let go), and with the **Menu** button that shows while the mouse moves,
  because a page cannot count on a keyboard. While it is open nothing goes to
  the game, as in the app. The dock has the app's **Controller** list (rumble
  strength, **Controllers…**, **Keyboard & mouse…**), **Full screen** and the
  **Stream statistics while playing** with the app's numbers (off, the compact line, every number;
  what the line shows and its corner under **General**), the panel
  **Voice & webcam…**; the app's stream menu has the same. From 1.0.1 the page also tells the
  host once a second how the picture arrives and plays here (`StatsUp`, as the app: frames
  arriving and shown, frame times, jitter, bit rate, loss, lost and dropped frames, its decoder's
  time), for the host's statistics of its guests; its Hello says so (`ABILITY_STATS`).
- **The connecting screen** (`gui/src/qml/connect/ConnectScene.qml`, on the page
  `js/connectscreen.js`): from being let in to the first picture the app's
  ground, the icon, the host's PS5, PS4 or computer, the line of dots with its
  pulses and the steps **<host> let you in** and **The picture comes**; the
  first frame drawn fades it into the game with a slight zoom. The same screen
  while the host's console sleeps or is woken and with the controller only, and
  when the connection is lost for good, with **Join again** and **Back**. Just
  talk never shows it. The dots move only while it is up and the page is seen;
  with less motion wanted nothing travels and it fades without the zoom.
  `test/web/connectscreen.test.mjs` checks which state, which words and the fade.
- **The chat** (`StreamChatPanel.qml` with `RoomChat.qml`; messages and emoji
  as `ChatBubble.qml` and `EmojiPicker.qml` draw them, the same as in the
  friends' chats) and **the options**
  (the "On your game picture" part of `settings/OverlaysPage.qml`, which the
  stream menu's Overlays › Options… opens in `StreamSettingsWindow.qml`).

What differs, on purpose: the menu's **Quality** has two of the app's presets,
**Default** (the browser's own scaling) and **HQ + spatial** (AMD FidelityFX
Super Resolution 1 on the device's graphics chip, WebGL 2, `js/upscale.js`, off by
default, only where the picture is shown larger than it comes); it has no
microphone of the console (the console's microphone a guest does not have in
the app either). Its **Controller** list has two lines more than the app's:
**Controls on the screen** and **DualSense…**, which only a browser needs.
Settings and presets are kept in the browser (`localStorage`), so they are per
browser and not shared with the app.

When the app's display changes, the page has to follow by hand: sizes, colours
and wording are written out in `web/js/hud.js`, `web/js/menu.js`,
`web/js/connectscreen.js`,
`web/js/options.js`, `web/js/chatview.js`, `web/css/game.css` and
`web/css/chat.css` next to the names of the QML files they come from.

## How the two find each other

A browser cannot send the app's UDP packets, and it cannot be handed an
address and a port to send to. What it can do is WebRTC, which needs each side
to know how the other can be reached and how it proves who it is:

    ICE name and password, the fingerprint of its certificate,
    and its addresses (in the own network, and on the internet as a STUN server saw it)

WebRTC leaves it to the application to carry that across. Here the meeting
point does, in two more notes:

1. The page makes its half of the connection, and leaves a note (role `g`,
   like a guest's) that says the above about the browser.
2. The host's app, which looks at the meeting point every 3 seconds while it
   shares, finds the note, makes its half, and leaves a second note of its own
   next to its usual one, with its answers to the browsers that are on their
   way in.
3. The page finds its answer. Both sides now send to each other's addresses at
   the same time, which makes ordinary routers let the other side in (the same
   hole punching as for the app), and the connection is made.
4. The page takes its note away again, the host its answer.

The notes are sealed with a key derived from the session's key:

    AES-256-GCM, key = HKDF-SHA256(session key, "psrpt coplay web note")
    text = base64url(12 random bytes | ciphertext | 16 byte tag)

AES-GCM rather than the ChaCha20-Poly1305 of everything else, because it is
what a browser brings along (WebCrypto). The meeting point cannot read these
notes either, and cannot write one. An app that does not know them (older than
this feature) ignores them: it cannot open them as notes of its own.

The meeting point needs nothing new for this. Its limits already fit (a note
is 150 to 700 characters, two notes per host, ten guests' notes per session),
and a web page may talk to it as long as it answers with
`Access-Control-Allow-Origin` (see `server/meeting-point/README.md`).

`coplay/include/coplay/web.h` has the exact layout of the notes.

## Why this is safe

- **Only somebody with the link can join.** Without the key a note cannot be
  written, and the host only ever answers a note it could open.
- **The connection cannot be taken over.** Each note names the fingerprint of
  its side's certificate, and WebRTC refuses a connection whose certificate
  does not match. A meeting point (or anybody else on the way) that swapped
  notes could at most keep the two from connecting.
- **Encrypted end to end** between the browser and the host's app (DTLS), like
  every WebRTC data channel. Inside it the packets of the app's protocol
  travel without their own header and seal, which the connection provides.
- **The key stays out of sight.** It stands behind the `#` of the link, the
  part of an address a browser never sends to a server. The page copies it
  into the tab's own storage and takes it out of the address bar at once, so
  that a screenshot or a stream of the browser window does not show it.
- **The page asks for nothing it does not need:** no cookies, no tracking, no
  third-party scripts, fonts or pictures. A content security policy only
  allows its own files and the request to the meeting point. The microphone is
  only asked for when the guest switches on "Take part in the voice chat"
  (Voice & webcam) or joins the voice chat in the stream menu.
- **The host stays in control.** Browser guests can be muted, set to watching
  and removed like everybody else, "Make a new invite" locks all old links
  out, and **Browsers allowed** on the Host page switches
  the whole thing off.

The page is as trustworthy as where it is served from: whoever can change the
files a guest loads could read the key. The built-in page is served straight
from this repository. A host who would rather not rely on that can serve the
folder `web/` from anywhere with HTTPS and enter that address under
**Settings → Network & invites → Page for browsers**; the links then lead there.

## The pieces

### In the app

- `coplay/src/web.cpp`: the notes, and what is needed to put a session
  description back together from one.
- `coplay/src/webrtc.cpp`: the WebRTC side, built on
  [libdatachannel](https://github.com/paullouisageneau/libdatachannel) (MPL
  2.0; with its libjuice for the connection and usrsctp for the data channel).
  One connection per browser, each with the one data channel the page opens.
  The channel delivers like UDP: no order, nothing sent again; the protocol
  repairs what it needs itself, as it does for the app.
- `coplay/src/host.cpp`: a browser guest is a `Guest` whose packets go through
  the gateway instead of the UDP socket. Everything after that is shared.

libdatachannel is fetched and built by CMake at a pinned commit, statically,
with only what data channels need. `-DCOPLAY_ENABLE_WEB=OFF` builds the app
without it; **Web browser** invites then do not appear.

A browser's connection has its own flow control. When a guest's line cannot
keep up, the host notices that packets pile up in front of it, holds the
picture back for that guest only, and starts it again with a fresh key frame
once the pile is gone. Sound, chat and the others are not affected.

### The page

`web/` is plain HTML, CSS and JavaScript modules: no framework, no build step,
nothing to install.

| File | |
| --- | --- |
| `js/meet.js` | the notes and the meeting point |
| `js/session.js` | the connection and the protocol |
| `js/video.js` | putting frames back together, decoding, drawing |
| `js/keypad.js`, `js/mouseaim.js`, `js/keysdialog.js` | keyboard and mouse as a controller: the conversion (a port of `gui/src/keymousepad.cpp`), catching the mouse, and the window **Keyboard & mouse** (a port of `gui/src/qml/settings/KeyboardPage.qml`) |
| `js/devicecheck.js`, `js/voicedialog.js`, `js/devices.js` | trying microphone, speakers and webcam (a port of `gui/src/devicecheck.cpp`), the window **Voice & webcam**, and the microphone and camera chosen there |
| `js/controllers.js`, `js/controllersdialog.js`, `js/generaldialog.js` | the controller settings (rumble strength, buttons by position, the touchpad from the D-pad, a controller taught its buttons, the stream menu's buttons; ports of `ControllersPage.qml`, `GeneralPage.qml`, `ControllerMappingDialog.qml` and `StreamSession`), and the windows **Controllers** and **General** |
| `js/padnav.js` | the controller outside the game: moving through the page as the app's controller moves through its pages (`gui/src/qmlcontroller.cpp`) |
| `js/version.js` | the version the stream menu names, the same as `PSRPT_VERSION` (a test checks it) |
| `js/setparts.js` | the pieces the app's settings pages are made of (group, row, switch, slider, …), for those two windows |
| `js/audio.js`, `js/audio-worklet.js` | game sound, voices, the microphone |
| `js/pad.js` | controller and keyboard |
| `js/touch.js` | controls on the screen |
| `js/dualsense.js` | a DualSense opened directly (WebHID) |
| `js/camera.js` | the own webcam and player picture |
| `js/connectscreen.js` | the connecting screen, from being let in to the first picture (a port of `gui/src/qml/connect/ConnectScene.qml`) |
| `js/hud.js`, `js/presets.js` | the display on the game picture and its presets |
| `js/menu.js` | the stream menu |
| `js/picture.js` | which picture from the host, and why, in the app's words (`gui/src/qml/picturewords.js`) |
| `js/options.js` | the options of the display |
| `js/rooms.js` | the list of public rooms |
| `js/app.js` | the page itself, and the session's chat |
| `js/chatview.js`, `js/chatmarks.js`, `css/chat.css` | one message, the emoji picker and the writing row for both chats, the session's and the friends' (ports of `ChatBubble.qml` and `EmojiPicker.qml`), and where reactions and readers' pictures go (`RoomChat.qml`, `FriendsPanel.qml`) |
| `js/friends/`, `css/friends.css`, `push-sw.js` | friends, chats and status: see [friends.md](friends.md) |
| `css/game.css` | how everything on the game picture looks |
| `pad/` | the controller pictures of the display |

It is published to GitHub Pages by `.github/workflows/pages.yml` whenever
`web/` changes on `main`.

**Versions.** The page speaks one version of the protocol, the newest. A host
with an older app is told to update; a page left open across an update of the
host says to reload. When the protocol changes, hosts that have not updated
yet cannot take browser guests until they do.

## The original picture, or a smaller one

Every guest, in the app and in a browser, chooses which picture the host sends
it, in the stream menu (**Auto**, **Original**, **Smaller**, next to Fit, Zoom
and Stretch) and in the app also under **Settings → Picture → Playing
together**:

- **Original**: the console's picture as it is, as before. A PS5 at home sends
  1080p60 at about 15 Mbit/s, usually H.265.
- **Smaller**: a picture the host's computer makes from the one it shows: 720
  lines (540 for a console that sends 720) at the console's frame rate, H.264,
  about 4.5 Mbit/s. Never the host's scenes or the display on top: the game
  alone, HDR mapped to ordinary colours.
- **Auto**, the default: the original while the connection carries it.

The menu says which one a guest gets and why, in a badge next to the bitrate
("Smaller picture") and a line above the dock ("Smaller picture, 1280×720 ·
Auto: your connection could not keep up with the original. The original is
tried again in 41 s."); the stats on the picture show it too ("720p smaller
picture"). The app and the page use the very same words
(`test/web/picture.test.mjs` keeps them alike).

**Auto** (`coplay/src/picture.cpp`, on the host, so that it decides alike for
the app and the page) starts on the original. Trouble is a picture that had to
start over for the guest (it asked for a key frame, or its browser fell so far
behind that the host held the picture back), or four seconds in which it had to
ask for more than 8 % of the picture again. Once is a hiccup; again within 20
seconds moves the guest to the smaller picture. After a minute without trouble
it tries the original again; when that fails within 45 seconds, the next try
waits twice as long, up to 16 minutes, and a try that holds starts the waiting
over at a minute. The first three seconds after a start or a switch do not
count: a new start always costs a key frame. A browser that cannot play the
console's H.265 says so, and Auto gives it the smaller picture for good.

**On the host.** **Settings → Picture → Offer a smaller picture** is on where
the graphics card has an H.264 encoder (VideoToolbox, NVENC, AMF, Quick Sync,
VA-API: the same table as for a game on this computer, `gui/src/pcsource.cpp`)
and off where it would encode with x264, which costs one or two processor cores
at 720p60. Off, every guest gets the original and is told that the host offers
only that. The host encodes the smaller picture once, however many guests get
it, and only while at least one does or is about to (`gui/src/smallerpicture.cpp`):
the stream window draws the decoded game picture a second time at 720p as NV12
and reads it back without waiting, as going live does
(`gui/src/qmlmainwindow_smaller.cpp`). A host that shows no picture itself (a
game on this computer, Controller only) cannot make it; guests who want it are
told so and get the original.

**On the wire** (`coplay/include/coplay/protocol.h`, `PictureStep`): a guest
sends `PictureUp` (its choice) until a `Picture` from the host shows it, and
now and then after that; the host answers only guests that sent one, with which
picture they get, which they are about to get, and why. Each picture numbers
its frames in a range of its own (the top two bits of the frame number) and its
parameter sets too (the top bit of the VideoConfig id): a relay's cache keeps
them apart, and a guest drops what still comes of the picture it left. A switch
waits for a key frame of the new picture, which comes with its parameter sets;
the guest's decoder follows their codec (the app's FFmpeg decoder and the page's
WebCodecs alike). Key frames are per picture: a guest on the smaller one that
falls behind asks the host's encoder, not the console, so it no longer makes
the picture start over for everybody. With a relay each picture that is in use
goes up once. Hosts and guests from before 0.8.0 ignore the new messages: such
a guest gets the original, and so does a new guest from such a host.

To try it on one machine, give `coplay-sim host` a second, H.264 stream as the
smaller picture and let guests choose (see below):

```bash
ffmpeg -f lavfi -i testsrc2=size=1920x1080:rate=60 -t 20 -c:v libx265 -b:v 15M -x265-params keyint=60:bframes=0 -f hevc original.h265
ffmpeg -f lavfi -i testsrc2=size=1920x1080:rate=60 -t 20 -vf scale=1280:720 -c:v libx264 -tune zerolatency -g 60 -b:v 4500k -f h264 smaller.h264
build/coplay/coplay-sim host original.h265 --size 1920x1080 --smaller smaller.h264
build/coplay/coplay-sim guest psrpt://… --picture smaller
```

## Public rooms

Opened without an invite, the page shows the list of public rooms
([server/rooms](../server/rooms)), the same list as the app's **Join → Public
rooms**, read again while it is open as often as the list asks (every 15
seconds unless it says otherwise, 5 to 60), as the app does: search by title, game,
host or language, a language to choose, and switches to hide full rooms and
rooms where the host lets each player in. Rooms that take browsers come first;
the ones whose host has switched browsers off ("App only"), that are full, or
that speak another version of the protocol are listed but cannot be joined.

**Join** on a room works like opening a link: the page takes the room's
invite, which names no address, and finds the host through the meeting point.
The list never sees anything of the session. A host who lets each player in
answers the browser's hello with "wait" instead of "welcome"; the page then
says on the room's card, as the app does, "Waiting for <host> to let you in…"
and "Knocking…", and keeps waiting for up to two minutes while the rest of the
page stays to look around. Turned away, or at a room closed to newcomers, it
says so and does not try again by itself. A supporter's room link pasted at the
top, or a host's twelve-digit room code typed there ([room-codes.md](room-codes.md)), is
looked up and joined at once, as in the app; a room link opened as the page's own
address shows its Join first, because a browser starts a page's sound only
from a click.

The list's address is `DEFAULT_ROOMS_URL` in `js/rooms.js`. Opened from
`127.0.0.1` or `localhost`, the page also takes `?rooms=` and `?meet=` from its
address, for trying things out with a list and a meeting point on the same
machine (see "Trying it on one machine" below). A cover in the list can only be
a picture on Sony's image server, which is also all the page's
Content-Security-Policy allows besides its own.

## Routers

A browser guest gets in where the app gets in without a forwarded port: with
ordinary home routers on both sides, and over IPv6. It does not get through
when a router gives every connection a new port (mobile networks often do) and
the other side's router is strict as well.

For those cases the host can forward a port, as for the app, but not the same
one: a browser's connection cannot share the socket the app's guests use. All
browser guests come in on one UDP port of their own, **one above the sharing
port (9411)** unless another is set under **Settings → Network & invites → UDP port for
browsers**. Forwarded to the host's computer, it lets a browser in whatever
the friend's router is like.

Since 0.7.0 the app asks the router to forward both ports by itself while it
shares (UPnP, **Settings → Network & invites → Open the ports on the router by
itself**, on by default) and takes the forwardings back when sharing stops; the
stream menu says whether the router did. See "The router opens the ports" in
[nat-traversal.md](nat-traversal.md). Where the router has UPnP off, the host
forwards them by hand as before.

If that port is in use by something else on the host's computer, the app says
so in the session's log and gives every browser a port of its own instead,
which works with ordinary routers but cannot be forwarded.

A browser that cannot get through says what helps, in the app's words, so that
the friend can pass it on: their home Wi-Fi instead of mobile data, or, when the
host shares from their own computer (not through a relay), the host forwarding
the port for browsers, "UDP 9411 unless they changed it; Settings → Network &
invites in the app", or the same VPN for both. The page does not know the host's
port for browsers (the link does not carry it), so it names the default; the app
says the same about the sharing port of its invite.

The link carries the host's choice of STUN server (`&stun=host:port`, or
`&stun=off`) when the host has set one under Settings → Network & invites; otherwise the page
asks Google's and Cloudflare's.

## On a home screen

The page can be installed: `web/manifest.webmanifest` names it, its pictures
(`web/img/icon-*.png`, made from the app's icon; the "maskable" one fills its square so that a
phone can cut its own shape from it) and that it opens full screen. Chrome and Edge then
offer to install it, which the page passes on as **Install this page** at its foot; on an
iPhone or iPad the way is **Share → Add to Home Screen**, and a line at the foot says so
there. On Android an invite link then opens in the installed page; on an iPhone or iPad
links open in Safari, and the installed page starts at its front, where a link can be pasted.

There is no service worker, on purpose: nothing of the page is kept on the device. A copy
kept there could be older than the host's app expects (see "The page for web browsers" in
[releasing.md](releasing.md)), and the page is of no use without a connection anyway.
`test/web/manifest.test.mjs` checks the manifest, the pictures and that it stays that way.

## Open in the app

On a phone or tablet (Android, iPhone, iPad; never on a computer, touch screen or not) an invite
or a room link that the page shows with Join also gets **Open in the app**, after Join and its
options: the same invite as the apps for phones open it (`mobile/`), `controltogether://-/KEY`
for the page's link (with `?meet=` for a meeting point other than the default; the host is found
there, as for a public room), an invite of the app as it is under the new scheme, and
`controltogether://r/<name>` for a supporter's room link, which the app looks up itself. Joining
in the browser stays first and as it was. Without the app on the device the browser does nothing
or says it cannot open the address, so a line under it leads to **Get the app**, as the page's
foot does there: `https://controltogether.com/app`, the apps' page, instead of the download for
computers. `web/js/applink.js`; `test/web/applink.test.mjs` checks which devices count and that
the page reads each link back as the same invite.

## Link previews

A chat app that shows a preview of a shared link reads the page's Open Graph
tags (`og:title`, `og:description`, `og:image`, `twitter:card` in
`web/index.html`). They are the same for every link, on purpose: what follows
the `#` (the key, who invites) never reaches the preview's fetcher, and a chat
app keeps a preview for days, so nothing of a session belongs in it (no game,
no players, no "Open now"). `test/web/manifest.test.mjs` checks that.

A supporter's room link, `https://play.controltogether.com/r/<name>`, is the one
exception: its path reaches the server, which answers with that room's own preview,
the name and nothing else ([server/links](../server/links/README.md#the-rooms-preview)).
Where no server answers `/r/`, the page's `404.html` sends it on to `#r=<name>`.

The picture, `web/img/og.png` (1200 x 630), is drawn from
`web/img/og-source.html` with headless Chrome and made a PNG of 256 colours:

```bash
P=$(mktemp -d) && "/Applications/Google Chrome.app/Contents/MacOS/Google Chrome" --headless=new \
  --disable-gpu --hide-scrollbars --allow-file-access-from-files --user-data-dir="$P" --no-first-run \
  --force-device-scale-factor=1 --window-size=1200,630 --screenshot="$P/og.png" "file://$PWD/web/img/og-source.html" \
  && ffmpeg -y -i "$P/og.png" -vf "split[a][b];[a]palettegen=max_colors=256:stats_mode=full[p];[b][p]paletteuse=dither=sierra2_4a" web/img/og.png
```

## The page's two addresses

The page's main address is `https://play.controltogether.com/` since 0.9.1
(`PAGE_URL` in `web/js/servers.js`, `PSRPT_PAGE_URL` in CMakeLists.txt). From 0.7.0
to 0.9.0 it was `https://play.gamernova.net/` (`OLD_PAGE_URL`), which stays for good
as the fallback: links of those versions lead there. Both are the same GitHub Pages
folder, passed on by BunkerWeb on jumpgate, so they never differ.

A browser keeps what a page remembers per address (its origin): the friends in
IndexedDB (`psrpt-friends`, `web/js/friends/store.js`), everything else in
localStorage under `psrpt.`. So whoever used play.gamernova.net would start empty at
play.controltogether.com. There the page offers once, at the top of the start page, to
**bring over your friends and settings from play.gamernova.net** (`web/js/carry.js`,
`web/js/carryoffer.js`, `web/carry.html`, `web/js/carrypage.js`):

1. A click opens `carry.html` of the old address as a small window of its own, with
   a random word for this one try after the `#` (which no server sees). It has to be
   a top-level window: Chrome, Safari and Firefox give a frame of another site a
   storage of its own (partitioned), so a hidden frame of play.gamernova.net inside
   play.controltogether.com would find nothing.
2. The window reads what the page kept at the old address and hands it to the page
   that opened it with `postMessage`, for the origin `https://play.controltogether.com`
   only: the browser delivers it to no other page. It does nothing at another address,
   in a frame, or without the page that opened it.
3. The page takes a message only from that window, from the origin
   `https://play.gamernova.net`, with this try's word, once. It puts the settings in
   place, takes the friends, says so to the window (which closes) and loads itself
   again, so that everything shows as if it had been set there.

Nothing of it goes to a server, and the old address keeps all of it.

**What comes over:** the friends as a backup or **Link another device** carries them
(`friendsBundle()` in `web/js/friends/client.js`): the identity's two key pairs, which
the page makes exportable for exactly that, as hex; friends, chats, groups and the
friends settings. The browser at the new address becomes **one more device** of the
identity, with device keys of its own made there, as non-exportable CryptoKeys. The old
address's device keys, prekeys and conversations are not exportable and stay where they
are: two addresses that were the same device would part ways in their ratchets and use
message keys twice. Friends get to know the new device as after a backup. From
localStorage: the name and picture, the recent sessions (put together with the ones
kept at the new address), Controllers, General, Voice & webcam, the controller skin and
the supporter key, the display's arrangements, the keyboard as a controller.
**Not:** the camera and microphone chosen (a browser names its devices differently for
every origin), permissions (camera, microphone, notifications: the browser asks again),
what one tab keeps (sessionStorage), and notifications for a closed page (a push
subscription belongs to its origin; it is made anew when notifications go on).

**When it is offered:** only at the new address, not in a frame, while friends are off
there (one identity per device) and as long as nothing was brought over, found missing
or turned down (`psrpt.carry` in localStorage). Settings of its own do not stop it.

**Repeat and cancel:** closing the window, Cancel, or a window that does not answer
within a minute leaves everything as it was. The settings are put in place first and
the same values again give the same result, so a try that stops after them can simply
be made again; the friends come over only while friends are off, so a second try never
makes a second device. While another tab of the new address has the friends, the
settings come over and the page asks to close that tab and try again. While the page is
joining a session or in one, a try does not start, and the page is not loaded again.

**What the edge must not send:** a `Cross-Origin-Opener-Policy` of `same-origin` on
either address cuts the window off from the page (`window.opener` is null) and nothing
comes over. On 2026-11-27 play.gamernova.net sent no `Cross-Origin-Opener-Policy` and no
`Cross-Origin-Embedder-Policy` (only `X-Frame-Options: SAMEORIGIN`, which concerns frames
only); a BunkerWeb service for a new address has to keep them empty as well:

```bash
curl -sI https://play.controltogether.com/carry.html | grep -i '^cross-origin'
curl -sI https://play.gamernova.net/carry.html | grep -i '^cross-origin'
```

Both should print nothing.

**Where it cannot work:** a page installed on an iPhone's or iPad's home screen keeps its
data apart from Safari's, and its windows open in Safari: there only **Link another
device** brings friends over. Safari deletes what a site keeps after seven days of using
Safari without visiting that site, and private windows keep nothing. Where a browser
blocks the window, the page says so; Link another device works there too.

**A new address of the page needs, before the app leads anybody to it:** a DNS record,
a BunkerWeb service like play.gamernova.net's (the reverse proxy to GitHub Pages with the
folder rewrite, the `/r/` route to `psrpt_room_preview.php`, empty CSP, permissions
policy, `Cross-Origin-Embedder-Policy` and `Cross-Origin-Opener-Policy`, a generous
request rate), and its origin on the list of every server on gamernova.net
(`PSRPT_MEET_ORIGINS`, `PSRPT_ROOMS_ORIGINS`, `PSRPT_LINKS_ORIGINS`,
`PSRPT_FRIENDS_ORIGINS`, `PSRPT_LOOKS_ORIGINS` in `api/psrpt_*.config.php` there).

**Tests:** `test/web/carry.test.mjs` (what is read and written, which messages count),
the friends test "the page's two addresses" in `test/web/friends-client.test.mjs` (the
bundle from the old store, a new device at the new address, a friend's messages reaching
both, against `php -S` with `server/friends`), and in a real browser
`test/web/carry-two-origins.mjs`: headless Google Chrome with a profile of its own, the
page served at `http://127.0.0.1:<port>` as the old address and `http://localhost:<port>`
as the new one (two sites, with only `servers.js` naming them), a friends server that
allows exactly those two origins, real clicks; also that a page of a third address that
opens `carry.html` itself gets nothing, and that `carry.html` in a frame does nothing.
Pass a folder to keep its screenshots:

```bash
node --experimental-default-type=module test/web/carry-two-origins.mjs /tmp/carry-shots
```

Tried in Chrome on a Mac only (2026-11-27). Not tried: Safari and Firefox, a phone
(Chrome on Android, Safari on iOS), and the two real addresses.

## Trying it on one machine

Without a console and without a second computer. PHP serves the page and the
meeting point from one address, `coplay-sim` plays a video as if it were the
console:

```bash
mkdir -p /tmp/psrpt-www && ln -sfn "$PWD/web" /tmp/psrpt-www/web \
  && ln -sfn "$PWD/server/meeting-point/psrpt_meet.php" /tmp/psrpt-www/psrpt_meet.php
php -S 127.0.0.1:8765 -t /tmp/psrpt-www &
build/coplay/coplay-sim host sample.h264 --voice --chat \
  --meet http://127.0.0.1:8765/psrpt_meet.php --stun off --web http://127.0.0.1:8765/web/
```

It prints a link for a browser on the same machine. For a public room on the
page's list, see [server/rooms](../server/rooms/README.md#trying-it-on-one-machine). A meeting point without
HTTPS is only accepted by the page when the page itself is opened from
`127.0.0.1` or `localhost`. There the page also puts `window.psrpt` into the
browser's console for a look inside (the session, the decoder's counters).

`build/coplay/coplay-tests web` and `... browser` run the tests of the notes
and of the host's side, with a stand-in for WebRTC; `... picture` those of the
original and the smaller picture.

With `--smaller smaller.h264` the host offers a smaller picture (see "The
original picture, or a smaller one"); the page then shows **Auto**, **Original**
and **Smaller** in its menu, and `coplay-sim guest … --picture smaller` joins
on it from the app's side at the same time.

## Not done

- The smaller picture is encoded with hardware only where it was tried: a Mac
  (VideoToolbox). NVENC, AMF, Quick Sync and VA-API come from the table that
  serves a game on this computer, but were not tried for it; nor were real
  networks, only the simulator's losses and a browser on the same machine.
- The smaller picture is drawn by the host's stream window: while that window
  is not drawn (minimized, say), the smaller picture stands still.
- The DualSense opened directly is checked against its report layout with built
  reports (`node --experimental-default-type=module --test test/web/*.test.mjs`,
  also run before the page is published), not yet with a real controller.
- Controllers other than a DualSense opened directly show no battery in a
  browser: the Gamepad API does not tell it.
- Teaching a controller its buttons, the touchpad from the D-pad and moving
  through the page with the controller are checked with built controller states
  (`test/web/controllers.test.mjs`, `test/web/padnav.test.mjs`), not yet with
  real controllers in every browser.
- Friends' notifications are checked with a stand-in for the browser's push
  service and its service worker (`test/web/friends-push.test.mjs`, which also
  opens the sealed pushes as RFC 8291's example says a browser does), not yet
  with real pushes from Chrome's, Firefox's or Apple's push services, nor on a
  phone. A notification while the page is open in another tab is not checked in
  a browser that allows notifications yet.
