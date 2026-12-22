# The companion: a phone, tablet or second window beside the app

A streamer has a phone or a tablet next to the keyboard, or a second monitor. The companion turns it into a control
panel for the app that runs the game: which scene is on air, the viewers' chat, who wants in, whose turn it is, the last
seconds as a clip. Without opening the stream menu over the game, and without installing anything: it is a page.

It belongs to one app and follows what that app does. The host of a room has it, a guest has it, and a guest who streams
gets the same pages for their own stream. It is there in the app for computers, on Android, iPhone and iPad, and for
whoever joined in a web browser: then the page of the session is "the app" for it.

## How a device gets in

1. **Settings → Companion** in the app shows a QR code (in a web browser: the button **Companion…** in the stream menu,
   and on the start page beside *Voice & webcam*). The phone's camera opens the page of its link,
   `https://play.controltogether.com/companion/#KEY?p=CODE`.
2. The app asks: *“Mika’s tablet” wants to be a companion*, and what it may do:
   - **Everything**
   - **Stream and chat**: scenes, alerts, chats and the viewer queue; not who is in the room, nor the device
   - **Only look**
3. From then on the device comes in by itself whenever the app runs. Settings lists every device, with what it may do and
   **Forget**.

## Why this is safe

- **The connection is a browser guest's** ([web-guests.md](web-guests.md)): two sealed notes at the meeting point, then a
  direct connection, encrypted from the device to the app. No server sees what passes, and in the same Wi-Fi it does not
  leave the house.
- **It has a room and a key of its own there.** No invite carries it, and no guest can find it. It counts as no session.
- **The QR code works once, for ten minutes, and while it is on the screen.** Somebody who photographed it, or saw it in a
  stream, gets nothing with it afterwards: the code in it is used up.
- **Nobody gets in without a word at the app**, not even with a right code. The answer counts only for the device the
  question was about, and a second click right after it for nobody.
- **The device and the question show the same number.** Somebody else who saw the code, on a stream for example, and was
  quicker has another one on their screen.
- **Each device has a token of its own**, kept in that browser; the app keeps only a fingerprint of it. That fingerprint
  opens nothing, but with it somebody could pretend to be the app, so *Export settings* leaves the companion out. *Forget*
  ends a device's token at once.
- **The app shows first that it is the app.** An old picture of a QR code still has the room's key, and with it somebody
  could answer a device in the app's place. So the device tells its code or its token only to an app that has shown that
  it knows it, over this very connection (`CompanionProof`): whoever sits in between has other certificates, and hears
  nothing. All the key is good for is to be in the way: a device that knows its app goes on
  looking for it, and never takes another in its place without a press.
- **The app decides, not the page.** Every press goes through the device's rights in the app; a page that was changed can
  do no more than its device may.

## The messages

`coplay/include/coplay/companion.h` has the first words (`hello`, `app`, `secret`, `wait`, `ok`, `no`) and how a message
goes in pieces. After `ok` everything is JSON, one object a message.

**From the app**

| | |
| --- | --- |
| `{"t": "set", "name": "room", "value": {…}}` | One part of the state, whole. All of them come first, afterwards a part when it changed. `null`: there is none now (no session, not live) |
| `{"t": "chat", "add": […], "drop": ["key"], "all": false}` | Messages of the viewers' chat, as `web/js/live/chat.js` keeps them. `all`: these are all there are |
| `{"t": "done", "id": 7, "error": ""}` | What became of a press |

**From the page**

| | |
| --- | --- |
| `{"t": "do", "id": 7, "what": "scene", "with": {"id": "brb"}}` | A press, and what belongs to it |
| `{"t": "see", "parts": ["room", "live"]}` | What the page shows now: the app sends pictures only for these |

### The parts

| Part | What it says |
| --- | --- |
| `app` | The app's name, version and device, `can`: every action that is possible now *and* allowed to this device, and its `rights` (1 to 3) |
| `session` | Host, guest or alone; title, game, one's own microphone and webcam |
| `live` | On air or not, since when, viewers, the scenes and which one is up, the places and their state. `ready` false: somebody who does not stream (yet), for whom the page puts it last |
| `room` | Who is here, whose turn it is, who waits at the door, how everybody plays, the invite (only with all rights) |
| `roomchat`, `chat` | The room's chat; the viewers' chat (its messages come as `chat` messages) |
| `queue` | The viewer queue, for whoever runs it |
| `alerts`, `overlays`, `display`, `looks` | What is shown, for viewers and on one's own game picture |
| `clips`, `sound`, `music`, `device`, `emotes` | Kept clips; how loud; the room's music; the picture and the connection; one's emotes |
| `shot.wide`, `shot.upright` | What goes out now, a few times a second, while a page shows `shots` |
| `scene.<id>` | A scene's small picture, while a page shows `scenes` |
| `emote.<pack>.<index>` | An emote's picture, while a page shows `emotes` |

`test/web/companion-demo.jsonl` has an example of each with all its fields. A part goes out again when something in it is
another than before; clocks (`seconds`, `leftSeconds`, `roundLeft`) go on by themselves on the page, and are sent only
when they jump.

### The actions

With *Stream and chat*: `scene`, `countdown`, `place`, `live-start`, `live-stop`, `chat-big`, `chat-hide`, `chat-send`,
`chat-test`, `alert-skip`, `alert-pause`, `alert-clear`, `alert-test`, `overlay`, `display`, `look`, `clip`, `say`,
`round-over`, `queue-on`, `queue-set`, `queue-keep`, `queue-remove`. With *Everything* also the room (`lock`,
`join-policy`, `mode`, `control`, `give`, `next-turn`, `pause-turns`, `extend-turn`, `can-play`, `kick`, `admit`,
`silence`, `cam-block`), one's own `mic`, `camera`, `hear`, `emote`, `music`, and the device (`volume`, `picture`,
`fullscreen`, `stats`, `wake`, `clips-on`, `clips-length`, `clip-remove`, `end`, `end-sleep`). An action nobody put on a
list needs all rights (`CompanionHost::Needs`). The host's words are those of [automation.md](automation.md).

An app that does not know a `what` answers with an error, and a page skips parts and fields it does not know: the page is
always the newest one, the app may be older. `app.can` lists what the app knows; the page shows nothing else.

## Beside a web browser

A page can be reached like an app: it leaves notes at the meeting point as a host does, with one certificate for all, and
answers the browsers that come (`web/js/companion/hostroom.js`). What is different there:

- **Browsers keep a page from knowing its own address in the house** and give it a name instead, `<uuid>.local`. The
  notes carry it (`CAND_NAME` in `web/js/meet.js`), so two browsers in one network find each other. The apps skip it.
- **It runs while the page is open.** In the background without a session it rests after a minute; the phone comes back
  by itself when the page does.
- **One tab has it**, by a lock of the browser's: the one with the session, or the one whose *Companion* window is open.
- **It shows what a browser guest has:** the turns and players, the room's chat, emotes, microphone and webcam, clips, how
  loud everything is, the music, the display on the game picture, the picture's shape, leaving (with rest mode where the
  host lets them). Scenes, alerts, looks, the viewers' chat and the viewer queue belong to who streams, and a browser
  cannot stream. *Full screen* is missing too: a browser allows it only for a press on the page itself.

## In the code

| | |
| --- | --- |
| `coplay/include/coplay/companion.h` | The room at the meeting point, who gets in, messages in pieces |
| `gui/include/companionhost.h` | In the app: the QR code, the devices, what changed since a device heard last |
| `gui/include/appcompanion.h` | What the app says and does; `gui/src/qml/scenes/CompanionScenes.qml` draws the scenes' small pictures |
| `gui/src/qml/settings/CompanionPage.qml`, `CompanionAsk.qml` | Settings › Companion, and the question who may do what |
| `mobile/core/include/ctcompanion.h` | On Android, iPhone and iPad: what `CompanionHost` is on computers, and what the app says |
| `AppCompanion.kt`, `CompanionWeb.kt`, `ui/CompanionAsk.kt` · `AppCompanion.swift`, `CompanionWeb.swift` | There: what the app does, its settings page (`web/companionsettings.html`) and the question |
| `web/companion/`, `web/js/companion/` | The page (`app.js`, `play.js`, `live.js`, `chat.js`, `room.js`, `more.js`, …) |
| `web/js/companion/pagehost.js`, `host.js`, `hostroom.js`, `guestparts.js`, `qr.js` | Beside a web browser: the window and which tab has it, the devices and what they hear, the room, what a guest's page says, the QR code |
| `coplay-sim companion` | The app's side without an app, to try the page: `--state test/web/companion-demo.jsonl` |

Tests: `coplay-tests companion`, `gui/companionhost-test` (test/companionhost.cpp), `ctcompanion-test`
(mobile/core/test/ctcompanion_test.cpp), `test/web/companion.test.mjs` and `test/web/companionhost.test.mjs`.
