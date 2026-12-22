# The companion: a phone, tablet or second window beside the app

A streamer has a phone or a tablet next to the keyboard, or a second monitor. The companion turns it into a control
panel for the app that runs the game: which scene is on air, the viewers' chat, who wants in, whose turn it is, the last
seconds as a clip. Without opening the stream menu over the game, and without installing anything: it is a page.

It belongs to one app and follows what that app does. The host of a room has it, a guest has it, and a guest who streams
gets the same pages for their own stream.

## How a device gets in

1. **Settings → Companion** in the app shows a QR code. The phone's camera opens the page of its link,
   `https://play.controltogether.com/companion/#KEY?p=CODE`.
2. The app asks: *Nico's tablet wants to connect*, and what it may do:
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
- **Nobody gets in without a word at the app**, not even with a right code.
- **Each device has a token of its own**, kept in that browser. *Forget* ends it at once.
- **The app decides, not the page.** Every press goes through the device's rights in the app; a page that was changed can
  do no more than its device may.

## The messages

`coplay/include/coplay/companion.h` has the first words (`hello`, `wait`, `ok`, `no`) and how a message goes in pieces.
After `ok` everything is JSON, one object a message.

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

An app that does not know a `what` answers with an error, and a page skips parts and fields it does not know: the page is
always the newest one, the app may be older. `app.can` lists what the app knows; the page shows nothing else.
