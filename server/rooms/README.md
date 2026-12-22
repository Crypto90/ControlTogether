# The list of public rooms

`psrpt_rooms.php` keeps the list of public rooms: sessions whose hosts want
them to be found. A host who chooses **Public** on the Host page puts the room
on the list while the session runs (a title, a language, the game, how many
play, who controls, whether the host lets each player in) and takes it off
when the session ends or the host closes it to newcomers. Anybody can read the
list, in the app under **Join → Public rooms** and on the page for web
browsers, and join a room from it.

The list only says how to find a room. Joining works like with an invite, and
nothing of a session passes through this file: no stream, no sound, no
controller. The one picture it keeps is a small still of the game that a host's
app sends now and then, so that people see what is played (below). A listed invite names no address (`psrpt://-/KEY`): the host is
found through the [meeting point](../meeting-point), and the list itself holds
nobody's address. Players still connect to the host directly and so learn its
internet address, as with every invite; with a listed invite that can be
anybody who reads the list, which the app says on its Host page.

The app uses `https://gamernova.net/api/psrpt_rooms.php` unless a user enters
another address under Settings → Network & invites → Public rooms. You only need this folder
if you run that one, or want one of your own.

## What it needs

- PHP 7.4 or newer with `mbstring`, behind any web server, with HTTPS. No
  database.
- A folder PHP can write to that is **not** served to the web. By default
  `psrpt-rooms` in the system's temporary folder; set `PSRPT_ROOMS_DIR` (as an
  environment variable, or the constant at the top of the file) for another.
- One web server instance, as with the meeting point: a room is a file on that
  machine.
- A meeting point. Public rooms only work through one, because their invites
  name no address. Usually it is the same server.

Load: a host announces its room every 15 seconds while the session runs, and
at once when something changes (a player joins, the game changes). A list is
read when somebody opens it or presses Refresh, and then every 15 seconds while
it stays open. A room is a file of about 600 bytes that disappears 45 seconds
after its host last announced it. `PSRPT_ROOMS_POLL_MS` slows all hosts down,
and the page's list with them (the app's list reads every 15 seconds while it
is open). `PSRPT_ROOMS_MAX` (500) is how many rooms the list holds at once.

Pictures: a host whose room shows a live picture sends one JPEG of at most
320×180 every 45 seconds (`PSRPT_ROOMS_PREVIEW_MS`), usually 5 to 20 KB, at
most `PSRPT_ROOMS_PREVIEW_MAX` (48 KB). Whoever looks at the list loads each
new picture once. `PSRPT_ROOMS_PREVIEW_MS=0` switches pictures off: the list
then tells hosts not to send any and shows covers only.

## Installing

1. Copy `psrpt_rooms.php` to the web server, next to the meeting point, for
   example as `https://example.org/psrpt_rooms.php`.
2. Open that address in a browser. It answers with the list, empty at first:

       {"v":1,"ok":true,"poll":15000,"rooms":[]}

3. In the app: Settings → Network & invites → Public rooms → Use my own… →
   `example.org/psrpt_rooms.php`. The switch beside **Public rooms** turns them
   off: nobody can host one, and Join shows no list.

The page for browsers reads the built-in list; a copy of the page of your own
reads another one when `DEFAULT_ROOMS_URL` in `web/js/rooms.js` names it.

## What a room says

| Field | What it is |
| :--- | :--- |
| `title` | The host's title for the room, up to 60 characters. Empty in the app becomes "Alex's room". |
| `lang` | The language the room speaks, two letters (`de`, `en`), or empty for any. |
| `game` | What runs on the console, as the console names it; empty on the home screen. |
| `preview` | 0, or when the host last sent a picture of the game (Unix time). The picture is served by the list itself at `?v=1&preview=<id>&t=<that time>`, so the list never makes anybody load a picture from anywhere else but Sony's image server and the list. |
| `title_id`, `cover` | The game's id (`PPSA12345`, `CUSA12345`) and a picture of it. The host's app finds the picture in Sony's public catalog by the title id (`m.np.playstation.com/api/catalog/v2/titles/<id>_00/concepts`, no login) and sends its address. A cover can only be an address on `image.api.playstation.com`, so a list never makes anybody load a picture from anywhere else; viewers ask Sony's server for a small copy (`?w=192`). |
| `host` | The host's name. |
| `twitch` | The Twitch logins of the players who stream there right now and chose to show it ("Show my stream in the room list"), the host first, at most 17 (16 guests through a relay); an empty list for none. Announced as `twitch=a,b`. Only channel names (3 to 25 of `a-z0-9_`), never an address: the app and the page build the links to twitch.tv themselves. |
| `initials`, `faces` | Who plays: one letter for each player, the host first (`?` for a player without a name), and for each the name of their picture on the list, or empty. Initials only, never the other players' names; a picture only where a player has chosen one in the app. The list serves the pictures itself, at `?v=1&face=<id>&h=<name>`, as JPEGs of at most 128×128. |
| `players`, `max` | How many are in the session, the host included, and how many fit. |
| `policy` | Who gets in: `ask` (the host lets each player in), `watch` (everybody, watching until the host lets them play), `open` (everybody, playing right away). |
| `control` | Who controls: `all` at once, `turns` one at a time, only the `host`, or `each` on a controller of their own (a game on the host's computer). |
| `console` | What the game runs on: `ps5`, `ps4`, `pc` (the host's computer) or `xbox` (the Xbox app on the host's computer); empty from an app older than 0.5. |
| `web` | Whether browsers can join. |
| `invite` | `psrpt://-/KEY`, plus `?meet=` when the host uses another meeting point. |
| `proto` | The version of the session protocol; a room of another version is shown, but cannot be joined. |
| `supporter` | `true` when the host supports the project: its app sent a valid supporter key with the room (below). The app and the page show a ♥ next to the title and list the room first. `false` for everybody else, as before. |

The key in a listed invite is the room's own, not the host's private invite:
the app makes a new one for every public session. Whoever has it can knock;
with `ask` the host still decides who gets in, and can close the room to
newcomers or remove and block a player for the rest of the session. The meeting
point keeps the room for the host that was there first
([server/meeting-point](../meeting-point/README.md), "Whose room it is"), so
nobody takes its place while it shares, and the app lists the room only once the
meeting point has it.

## The requests

```text
GET  ?v=1
  → {"v":1,"ok":true,"poll":15000,"rooms":[{"id","title","lang","game","host","players","max",
     "policy","control","web","invite","proto","title_id","console","cover","initials","twitch",
     "faces","preview","since","supporter"}, ...]}
GET  ?v=1&preview=<id>&t=<time>
  → the room's picture (image/jpeg), 404 when it has none
GET  ?v=1&face=<id>&h=<name>
  → a player's picture (image/jpeg)

POST v=1 action=announce id=<16 hex> token=<32 hex> title= lang= game= host= players= max=
     policy= control= web=0|1 invite= proto= [title_id=] [console=] [cover=] [initials=] [twitch=]
     [supporter=<supporter key>]
POST v=1 action=preview id=<16 hex> token=<32 hex> image=<JPEG, base64url without padding>
POST v=1 action=faces id=<16 hex> token=<32 hex> faces=<for each player: a JPEG or nothing, base64url, comma-separated>
POST v=1 action=remove id=<16 hex> token=<32 hex>
  → {"v":1,"ok":true,"poll":15000,"preview":45000}  or  {"v":1,"ok":false,"error":"..."}
```

`preview` in the answer is how often a host sends a picture, in milliseconds, or 0
for none; a list that does not answer with it (an older copy of this file) gets
no pictures. A picture is taken only for a room on the list, from its own host,
as a JPEG of at least 16×16 and at most 640×360 pixels, and at most one every
half that time (429 otherwise). It goes when the room goes.

The players' pictures come with `action=faces`, from the room's host, whenever
the players change: for each player in the order of `initials` a JPEG of at
most 128×128 and `PSRPT_ROOMS_FACE_MAX` (8 KB; the app sends 64×64, about 2 to
4 KB) or nothing. They go when the room goes, and a picture nobody has any more
goes at once.

The first announce of an id keeps a hash of its token; only that host can
change or remove the room afterwards (403 otherwise). A host's app makes a new
id and token for every session.

The list puts the rooms that have room for more first, the supporters' rooms
first among them, and then the ones open longest. Full rooms come last, the
supporters' first among them too.

## Supporters' rooms

People who support the project have a supporter key
([docs/supporters.md](../../docs/supporters.md)). A host's app sends it with
its room (`supporter=`), but only to the project's own list, the built-in
address: never to a list somebody else runs, which could use the key on the
project's relay and room links. The list checks the key as the room links do,
with the project's public key alone: the signature, the list of withdrawn
keys, the date it runs out. A valid key marks the room (`"supporter":true`),
and the app and the page show a ♥ next to it and list it first.

- `PSRPT_SUPPORTER_PUBKEY`: the project's public key (base64url, as in
  `CMakeLists.txt`). Empty (the default): no room is marked.
- `PSRPT_SUPPORTER_REVOKED`: the file with withdrawn ids, one per line; the
  same one the room links read. Empty: none.

The key is checked again with every announcement, so a key that runs out or is
withdrawn loses its mark within 15 seconds. A key that is not valid, or none,
lists the room as before, without a mark; so do apps older than 0.7.0. The
list keeps only the mark: never the key or its id, and it writes them to no
log. It needs PHP's `sodium` (in PHP since 7.2); without it no room is marked.

## What to tell a reverse proxy or web application firewall

The same as for the meeting point ([its README](../meeting-point/README.md#what-to-tell-a-reverse-proxy-or-web-application-firewall)):

- **Methods:** `GET` for the list and the pictures, `POST` with
  `application/x-www-form-urlencoded` for a host: under 2 KB for a room, under
  64 KB for a picture, under 96 KB for the players' pictures.
- **Rate limit:** per client address, at least 1 request per second.
- **No bot challenge** on this path: the client is an app or a script on the
  page. The app sends `User-Agent: ControlTogether/<version>`.
- **Status codes:** 400 for malformed requests and rooms, 403 for a room that
  belongs to somebody else, 503 when the list is full or cannot write.
  Everything else is 200.
- **Caching:** none for the list (`Cache-Control: no-store`). A picture may be
  kept for ten minutes (`Cache-Control: public, max-age=600`): its address names
  the moment it was taken.

## Web browsers

The page for browsers reads the list from another address than its own, so the
answers need `Access-Control-Allow-Origin`. Set `PSRPT_ROOMS_CORS` to `*` if
nothing in front of the script adds it; leave it empty if your reverse proxy
adds it already (two such headers count as none). The page only reads the list;
it never hosts a room. It fetches the pictures the same way (and shows them from
memory), so they need the header as well, and the page's
Content-Security-Policy needs no address of the list.

`PSRPT_ROOMS_ORIGINS` lists the pages that may use the list, as origins
separated by commas; one from any other page is answered with 403, the app is
never refused by this. Empty (the default) lets every page in.

## One address, many rooms

`PSRPT_ROOMS_PER_ADDRESS` limits the rooms one address may have on the list at
the same time (0, the default: no limit). Without it, one address announcing a
few hundred made-up rooms every 15 seconds could fill the list. The script keeps
a keyed hash of the address with each room, under a key that changes every day,
and the hash goes with the room; the address itself is written nowhere. A host
that goes over it gets 429 and its room is not listed; the rooms it has keep
going. Behind a reverse proxy that does not hand PHP the client's address, name
the header it passes it in (`PSRPT_ROOMS_CLIENT_HEADER`, `X-Real-IP` or
`X-Forwarded-For`), or every host counts as one address.

Every setting can also go into `psrpt_rooms.config.php` next to the script,
which returns them as an array; an environment variable wins over the file, the
file over the constant in the script.

## Counting the day's rooms

Off unless `PSRPT_ROOMS_STATS_DIR` names a folder (not reachable from the web).
Then the script keeps one small file per day there, `rooms-YYYY-MM-DD.json` (UTC):

```json
{"v":1,"day":"2026-11-25","rooms":12,"supporter_rooms":3,"peak_rooms":4,"peak_players":11,
 "on_ps5":8,"on_ps4":1,"on_pc":2,"on_xbox":0,"on_unknown":1,"on_gc":1}
```

- `rooms`: rooms put on the list that day; `supporter_rooms` of them by a
  supporter (a valid key); `on_…` what their games ran on (`unknown`: an app too
  old to say). `on_gc` counts the rooms of `on_pc` and `on_xbox` whose computer was
  a game computer (controltogether-host, the app's `gc=1`, from 0.8.0): a part of them, not
  a kind of its own. Days counted before have no `on_gc`.
- `peak_rooms`, `peak_players`: the most rooms on the list at once, and the most
  players in them at once, counted whenever a room came or one grew.

Numbers only: no title, game, name, id or address. The same folder can hold the
meeting point's counts (`PSRPT_MEET_STATS_DIR`, `meet-…` files): every public
room is also a session there, so the day's private sessions are about the
meeting point's `sessions` less the list's `rooms`.

## Room codes

Since 0.9.8 the list also keeps room codes ([docs/room-codes.md](../../docs/room-codes.md)):
twelve digits a host can tell somebody instead of an invite, for any session, listed or not.
The host's app keeps its invite here, sealed under an alias worked out from the code; this file
never sees the code or the invite, and lists nothing of it.

```text
POST v=1 action=code alias=<64 hex> token=<32 hex> data=<the sealed invite, base64url without padding>
POST v=1 action=uncode alias=<64 hex> token=<32 hex>
  → {"v":1,"ok":true,"refresh":60000}  or  {"v":1,"ok":false,"error":"..."}
GET  ?v=1&code=<64 hex>
  → {"v":1,"ok":true,"data":"..."}
  → 404 {"v":1,"ok":false,"error":"no room has this code"}
  → 429 {"v":1,"ok":false,"error":"too many codes tried","retry":<seconds>}
```

The first `code` of an alias keeps a hash of its token: only that host can send it again or take
it back (403 "this code belongs to somebody else" otherwise). A code not sent again for
`PSRPT_ROOMS_CODE_TTL` seconds (180) leads nowhere; the app sends it every `PSRPT_ROOMS_CODE_MS`
(60 s, the answer's `refresh`). Limits, per address and hour, counted under a keyed hash of the
address that is never written down: `PSRPT_ROOMS_CODE_LOOKUPS_PER_HOUR` lookups (20, found or not,
so that guessing a code stays hopeless) and `PSRPT_ROOMS_CODE_PUTS_PER_HOUR` codes sent (600).
`PSRPT_ROOMS_CODES_MAX` codes at the same time (2000, about 1 KB each). An older copy of this file
answers `action=code` with "malformed request" and a lookup with its rooms: the app and the page
then say that the list does not know room codes yet.

## What it stores, and what it can see

- Stored: per room what the table above lists, a hash of the host's token, when
  the room was announced first and last, its newest picture and its players'
  pictures, until 45 seconds after the last announcement; with a limit per
  address, also a keyed hash of the announcing address (the key changes every
  day). Of a supporter key only whether it was valid, never the key or its id.
  No IP addresses, no log. With `PSRPT_ROOMS_STATS_DIR` set, also the day's
  counts (above): numbers only.
- Of a room code: its alias, the sealed invite (which only the code opens), a
  hash of the host's token and when it was last sent, until three minutes after
  that; and for the limits, per hour, a count under a hash of the keyed address
  hash, gone when the next hour begins. Never the code, the invite or who looks
  it up.
- Everything in a room is public by design: the host chose to list it. What a
  room says is written by its host; the script only checks that it is text of
  the right length, without control characters (‹ and › stand for < and >, so
  that no reader finds a tag in it), and that the invite names no address. The
  same holds for its picture: a still of whatever the host's screen shows of the
  game, checked only for being a small JPEG. The app sends one only while the
  host leaves "Live picture in the list" on, and never in streamer mode. The
  players' pictures are the ones they chose in the app; whoever joins a public
  room is shown in its list with that picture and the first letter of their
  name.
- Like any web server it sees the IP address a request comes from, and the web
  server in front of it may log that as it logs everything else.

## On gamernova.net

Next to the meeting point, as `api/psrpt_rooms.php`. Everything said about the
meeting point there applies: BunkerWeb's rate limit for `^/api/.*\.php`, one
web container (the temporary folder is fine, rooms live for 45 seconds),
`Access-Control-Allow-Origin` from BunkerWeb (so `PSRPT_ROOMS_CORS` stays
empty). `api/psrpt_rooms.config.php` lets only this project's page and the site
use it from a browser (`PSRPT_ROOMS_ORIGINS`), limits an address to 4 rooms
(`PSRPT_ROOMS_PER_ADDRESS`; Apache takes the client's address from BunkerWeb's
`X-Real-IP`, so no client header is needed), and has the project's public key
(`PSRPT_SUPPORTER_PUBKEY`) and the room links' list of withdrawn keys
(`psrpt_links_data/revoked.txt`, `PSRPT_SUPPORTER_REVOKED`), so that one
withdrawn id counts for both. It counts the day's rooms into
`psrpt_stats_data/` (`PSRPT_ROOMS_STATS_DIR`), next to the meeting point's
counts; the site's admin panel shows them. And the site's rules for a new
public entry point apply if the file goes into
the website's repository: a row in the threat model (public `GET` and `POST`
without a session), a line in the architecture overview, and the privacy note
above.

## Trying it on one machine

```bash
mkdir -p /tmp/psrpt && ln -s "$PWD/server/meeting-point/psrpt_meet.php" "$PWD/server/rooms/psrpt_rooms.php" "$PWD/web" /tmp/psrpt/
PSRPT_ROOMS_CORS='*' PSRPT_MEET_CORS='*' php -S 127.0.0.1:8765 -t /tmp/psrpt &
build/coplay/coplay-sim host video.h264 --name Nova --stun off \
  --meet http://127.0.0.1:8765/psrpt_meet.php --web http://127.0.0.1:8765/web/ \
  --public "Evening session" --rooms http://127.0.0.1:8765/psrpt_rooms.php \
  --lang en --game "A game" --policy ask --admit-after 10 --preview picture.jpg
```

`--preview` sends that JPEG as the room's picture, as often as the list asks;
`--face small.jpg` gives the simulated host a picture in the list. Guests from
`coplay-sim guest INVITE --name Mia` show as initials. `--supporter KEY` sends a
supporter key with the room: with a key pair of your own
(`build/coplay/supporter-keys new pair.key`, then `issue pair.key --days 1`) and
`PSRPT_SUPPORTER_PUBKEY` set to its public key, the room gets its heart, in the
app and in the browser. The app sends its own key only to the project's list,
never to this one.

The simulated host lists its room, lets each player in after ten seconds
(`--refuse` turns them away instead) and takes the room off the list when it
stops. Then:

- **App:** start it with `PSRPT_ROOMS_URL=http://127.0.0.1:8765/psrpt_rooms.php`
  and `PSRPT_MEET_URL=http://127.0.0.1:8765/psrpt_meet.php` in the environment
  and open **Join… → Public rooms**.
- **Browser:** open
  `http://127.0.0.1:8765/web/?rooms=http://127.0.0.1:8765/psrpt_rooms.php&meet=http://127.0.0.1:8765/psrpt_meet.php`.
  The page takes `rooms=` and `meet=` from its address only when it is served
  from `127.0.0.1` or `localhost`.
