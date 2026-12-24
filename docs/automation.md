# Local automation

Programs on the host's own computer can run its sessions: a booking system that
hands a console to one group after another, a stream deck, a script. They talk
to the app over HTTP on `127.0.0.1`, with a key.

It is off until it is switched on: **Settings → Network & invites → Automation →
Local automation**. The page shows the port (9420 unless another is set) and
copies the key.

## What keeps it safe

- It listens on `127.0.0.1` only. No other computer reaches it, whatever the
  router or firewall says.
- Every request carries the key: `Authorization: Bearer <key>`. Without it, or
  with another one, the answer is `401`. **New key…** on the same page shuts out
  every program that has the old one.
- Web pages are refused, key or not: a browser sends an `Origin` header with
  every request a page makes, and a request with one gets `403`. So does a
  request for a host name other than `127.0.0.1` or `localhost`, which keeps out a
  page whose own name was pointed at this computer.
- Request bodies are at most 16 KB, a request has to arrive within 10 seconds,
  and at most 8 event streams are open at once.

The answers carry the session's invites. Treat the key like an invite: who has
it can let anybody in.

## Requests

Everything is JSON. Every answer has `"ok": true` or `"ok": false` with an
`"error"` in words.

```bash
KEY=…   # Settings → Network & invites → Automation → Copy key
curl -s -H "Authorization: Bearer $KEY" http://127.0.0.1:9420/v1/status
```

```bash
curl -s -H "Authorization: Bearer $KEY" -H "Content-Type: application/json" \
  -d '{"locked": true}' http://127.0.0.1:9420/v1/lock
```

| Status | Meaning |
|---|---|
| 200 | Done (or here is the status) |
| 400 | The request is not right: the error says what |
| 401 | The key is missing or wrong |
| 403 | From a web page, or for another host name |
| 404 | No such action |
| 405 | `GET` where `POST` is needed, or the other way round |
| 409 | No session is shared right now |
| 413 | The body is larger than 16 KB |
| 503 | Too many event streams are open |

### `GET /v1/status`

```json
{
  "ok": true, "api": 1, "app": "ControlTogether", "version": "0.7.0",
  "session": {
    "hosting": true, "guest": false,
    "title": "Friday night", "game": "A racing game", "public": false,
    "locked": false, "joinPolicy": "ask", "maxGuests": 4, "consoleAsleep": false,
    "invites": { "app": "controltogether://…", "lan": "controltogether://…", "internet": "controltogether://…", "web": "https://…" },
    "mode": "one-at-a-time",
    "control": {
      "policy": "turns", "holder": 1, "next": 2, "turnSeconds": 600, "leftSeconds": 412,
      "paused": false, "mayPass": false, "hostTakesTurns": true, "skipAbsent": true,
      "guestSystemButtons": false, "order": [0, 1, 2]
    },
    "players": [
      { "slot": 0, "name": "Nico", "host": true, "canPlay": true, "inControl": false, "web": false,
        "voice": true, "camera": false, "controller": true, "battery": 80 },
      { "slot": 1, "name": "Ann", "host": false, "canPlay": true, "inControl": true, "web": true,
        "voice": false, "camera": false, "controller": true, "battery": 255, "rttMs": 23 }
    ],
    "waiting": [ { "id": "3", "name": "Ben", "web": false } ]
  }
}
```

- `session` is `null` while no session runs; `"hosting": false` while this
  computer plays without sharing, or is a guest itself. Actions need a shared
  session, except `clip`.
- `slot` is a player's place: 0 is the host, guests count from 1.
- `holder` and `next` are `null` when nobody is. `leftSeconds` is `null` without
  a clock.
- `battery`: 0 to 100, 254 on a cable, 255 not known.
- `waiting`: who knocked and waits to be let in (join policy `ask`).

### `GET /v1/events`

Server-sent events: the status at once, and again whenever something changes
(somebody joins or leaves, the turn moves on, an action was done). Lines that
begin with `:` keep the connection alive every 15 seconds.

```bash
curl -sN -H "Authorization: Bearer $KEY" http://127.0.0.1:9420/v1/events
```

```
event: status
data: {"ok":true,"api":1,…,"session":{…}}
```

The time left of a turn counts down without events: work it out from
`leftSeconds` and the time the event came.

### Actions: `POST /v1/<action>`

| Action | Body | What it does |
|---|---|---|
| `lock` | `{"locked": true}` | Nobody new gets in (who was in may come back) |
| `join-policy` | `{"policy": "ask"}` | Who gets in from now on, in a private session as in a public room: `ask`, `watch-first` or `open` |
| `max-guests` | `{"count": 4}` | Room for 1 to 7 friends (a room of 8 with you), up to 15 with a relay (16) |
| `new-invite` | | A new invite; the old ones stop working. Who is in stays and is handed the new one, so that they get back in by themselves (not viewers from the queue, and apps from before 1.4.6 cannot take it). Answers with `invites` |
| `start-over` | | **End for everyone, new invite**: every guest is told the session has ended, the chat starts empty, only the new invite gets in. The game goes on. Answers with `invites` |
| `mode` | `{"mode": "one-at-a-time"}` | `together`, `one-at-a-time`, `only-me`, `each-their-own` (a game on this computer only) |
| `control` | `{"policy": "turns", "turnMinutes": 10}` | Who plays when one plays at a time. Any of `policy` (`pick-up`, `host-decides`, `turns`), `turnMinutes` (0 = no clock, up to 240), `mayPass`, `hostTakesTurns`, `skipAbsent`, `guestSystemButtons` (true or false) |
| `give` | `{"slot": 2}` | That player plays now; taking turns: their turn begins |
| `next-turn` | | Taking turns: the next player's turn |
| `pause-turns` | `{"paused": true}` | Taking turns: the clock stands still, or runs again |
| `extend-turn` | `{"minutes": 5}` | Taking turns: more time for this turn |
| `turn-order` | `{"slots": [2, 0, 1]}` | Taking turns: the order; who it leaves out keeps their order after it |
| `can-play` | `{"slot": 2, "allowed": false}` | A guest plays, or only watches |
| `kick` | `{"slot": 2, "block": false}` | Removes a guest; with `"block": true` also for the rest of the session |
| `admit` | `{"id": "3", "allow": true}` | Lets somebody who waits in, or not (`id` from `waiting`) |
| `say` | `{"text": "Five minutes left!"}` | Writes in the chat as the host (at most 400 bytes) |
| `round-over` | | The [viewer queue](viewer-queue.md): this round is over, everybody from the queue leaves and the next ones are called |
| `clip` | | Saves a [clip](clips.md) of the last seconds, as the app's own key does; also as a guest, or while you play alone. Answers with `seconds` |

What an action changes holds for this session. The host's own choices for the
next sessions are the ones made in the app.

## A booking system, step by step

1. Before the first group: `control` with `{"policy": "turns", "turnMinutes": 15,
   "hostTakesTurns": false, "guestSystemButtons": false}` and `lock` with
   `{"locked": false}`.
2. Hand the group the `web` (or `app`) invite from `/v1/status`. Read it anew for each session: after one
   with the [viewer queue](viewer-queue.md) or a [room link](supporters.md#the-room-link) on, the next has another.
3. Watch `/v1/events`: who is here, whose turn it is.
4. Near the end of the slot: `say` a warning.
5. At the end: `start-over`. Everybody of this group is out, the next group gets
   the new invite from its answer.

## Not part of it

- Starting or ending the stream from the console itself, or switching consoles:
  the app does that, by hand.
- Anything from another computer. A program elsewhere needs a program on the
  host's computer that it talks to.

## On phones and tablets

The Android and iOS apps have the same, in their systems' ways.

**The command line** (`join`, `share`, `stream`, `list`) is there for other apps,
shortcuts and the app's icon (a long press: Join, This device, your consoles,
the last session):

| | Android (intents to the app) | iPhone, iPad (Shortcuts and Siri) |
|---|---|---|
| `join <invite>` | `am start -a net.gamernova.controltogether.action.JOIN --es invite "<invite or room code>"` | **Join a session** |
| `share` | `am start -a net.gamernova.controltogether.action.SHARE` (this device's screen; Android asks first) | **Share this device** (iOS's window starts it) |
| `stream <console>` | `am start -a net.gamernova.controltogether.action.PLAY --es console "<its name or address>"` | **Play my console** |
| `list` | `LIST` below | the consoles **Play my console** offers |

`join` asks on the screen before it joins, as for every invite from outside the app:
whose session it is, and whether the microphone is on. The icon's own shortcut to the
last session does not.

**The local automation** is off until it is switched on: **Settings → Automation →
Local automation**.

- Android: broadcasts to `net.gamernova.controltogether/.AutomationReceiver` with
  the key (Settings → Automation → **Copy key**) in the extra `key`. The answer is
  the JSON above in the broadcast's result data, its status the result code:

  ```bash
  adb shell am broadcast -n net.gamernova.controltogether/.AutomationReceiver \
    -a net.gamernova.controltogether.action.LOCK --es key "$KEY" --ez locked true
  ```

  `STATUS`, `LIST`, `LOCK` (`locked`), `MODE` (`mode`: `together`,
  `one-at-a-time`, `only-me`), `KICK` (`slot`), `ADMIT` (`id`, `allow`), `SAY`
  (`text`), `CLIP`. Other apps such as Tasker send them the same way.
- iPhone and iPad: the Shortcuts actions **Session status** (the JSON above),
  **Lock the session**, **How everybody plays**, **Remove a guest**, **Let in**,
  **Write in the chat** and **Save a clip**. iOS runs them only for the device's own user, so
  they take no key.

The rest of the desktop's actions (`join-policy`, `max-guests`, `new-invite`,
`start-over`, the turns) come to the apps with the hosting they need.
