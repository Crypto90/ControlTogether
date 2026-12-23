# Room links

`psrpt_links.php` keeps the room links of supporters: an address of one's own,
such as `https://play.controltogether.com/r/nico`, that always leads to the session
the supporter hosts right now, whatever invite it has ([docs/supporters.md](../../docs/supporters.md)).
`psrpt_room_preview.php` next to it gives such a link a preview of its own in chat
apps ([below](#the-rooms-preview)).

While a supporter with a room link hosts, their app sends the session's invite
here: when the session starts (with a relay, once it is connected), when it gets a
new invite, and every five minutes (`PSRPT_LINKS_REFRESH_MS`); when it ends, or the
project's relay turns it away, the app takes it back. Whoever opens
the link, on the page for web browsers or by pasting it into the app's Join,
gets that invite from here and joins as with the invite itself. While nobody
hosts on it, the link says so.

Only a valid **supporter key** claims a name. The file checks it with the
project's public key alone, the way the app does (`coplay/include/coplay/supporter.h`):
no database of supporters, no account. A name belongs to the key's id, so a
renewed key keeps it; a supporter has one name at a time, and taking another
gives the first one back. After the support ends the link says so, and the
name stays its owner's for `PSRPT_LINKS_KEEP_DAYS` (90) before somebody else
may take it.

What it keeps: for each name, the key's id and expiry and the current invite.
No IP addresses, no log of its own. Whoever knows a room link can join like with
the invite; a host who wants to choose lets people in by hand (Host page, **Ask
to join**).

The app and the page use `https://gamernova.net/api/psrpt_links.php`. A fork
that wants room links runs this file with a key pair of its own
(`supporter-keys new`, see docs/supporters.md) and builds the app with
`-DPSRPT_SUPPORTER_PUBKEY=...` and its own `-DPSRPT_SERVER_BASE`.

## What it needs

- PHP 7.4 or newer with `sodium` (part of PHP since 7.2 on most systems), behind
  any web server, with HTTPS. No database.
- A folder PHP can write to that is **not** served to the web: `PSRPT_LINKS_DIR`,
  by default `psrpt-links` in the system's temporary folder. The file puts an
  `.htaccess` with `Require all denied` into it as well.
- The project's public key in `PSRPT_SUPPORTER_PUBKEY` (base64url, as
  `supporter-keys new` prints it). Without it nobody can claim a link.

## Settings

Each one is a constant at the top of the file, or an environment variable of the
same name, or an entry in `psrpt_links.config.php` next to the file that returns
them as an array (an environment variable wins over the file, the file over the
constant), so that a newer `psrpt_links.php` replaces the old one as it is:

```php
<?php
return [
    'PSRPT_LINKS_DIR' => '/var/lib/psrpt-links',
    'PSRPT_SUPPORTER_PUBKEY' => '...',
    'PSRPT_SUPPORTER_REVOKED' => '/var/lib/psrpt-links-revoked.txt',
    'PSRPT_LINKS_ORIGINS' => 'https://play.controltogether.com,https://play.gamernova.net,https://crypto90.github.io',
];
```

| Setting | Default | What |
|---|---|---|
| `PSRPT_LINKS_DIR` | system temp `psrpt-links` | where the links are kept |
| `PSRPT_SUPPORTER_PUBKEY` | none | the project's public key |
| `PSRPT_SUPPORTER_REVOKED` | none | a file of withdrawn supporter ids, one per line |
| `PSRPT_LINKS_REFRESH_MS` | 300000 | how often a host sends its invite again |
| `PSRPT_LINKS_TTL` | 900 | seconds after which an invite not sent again counts as not hosting |
| `PSRPT_LINKS_KEEP_DAYS` | 90 | days a name stays its owner's after the support ended |
| `PSRPT_LINKS_ORIGINS` | every page | web pages that may use it from a browser (the app sends no Origin) |
| `PSRPT_LINKS_CORS` | none | `Access-Control-Allow-Origin` for the page, unless a proxy adds it |

## The protocol

Reading: `GET ?v=1&name=nico` answers
`{"v":1,"ok":true,"name":"nico","spelling":"Nico","live":true,"invite":"psrpt://...","web":"https://...","since":...}`,
or `"live":false` while nobody hosts on it, 404 for no such link and 410 when the
support behind it has ended. The name typed with capitals (`name=Nico`) is the same link.

A host: `POST` with `v=1`, `action=set` (`name`, `key`, `invite`, optional `web`,
optional `spelling`), `action=clear` (`name`, `key`) or `action=check` (`name`, `key`:
whether the name is free or already this key's). The spelling is the name as its
owner writes it, for the room's preview ("Nico’s room"): the same name, only capitals
may differ; a set without one (an app of 0.8.0) keeps the one kept so far. The top of
the file has the details.

## Trying it

`php test/server/links.test.php` starts PHP's own server with a copy of the file,
makes a key pair of its own and goes through claiming, reading, refreshing,
moving, names, keys that ran out or were withdrawn, and pages from elsewhere.

## The room's preview

`psrpt_room_preview.php` gives a room link a preview of its own in chat apps:
"Nico’s room · ControlTogether", "Join from your browser or the app, whenever
Nico plays." and a picture of 1200 x 630 with the name in it, spelt as its owner
writes it (the `spelling` above; the addresses stay in small letters). A chat app's preview
fetcher sends the link's path (`/r/nico`) to the server, never what follows a `#`,
so the address of a room link is `https://play.controltogether.com/r/nico` since 0.9.1
(`https://play.gamernova.net/r/nico` from 0.8.1, which keeps working); the links of
0.8.0 and before (`…/#r=nico`) keep working, with the page's own preview.

Only the name is in a preview, never anything about a session (no game, no players,
no "Open now"): a chat app keeps a preview for days. Only a name the room links know,
while the support behind it runs, gets a picture; any other name gets the page's own
preview (answered 200 all the same, so that a chat app previewing a mistyped link is
no bad visitor at the edge). People who open the link go on to the page for web
browsers as `https://play.controltogether.com/#r=nico` (a `<meta http-equiv="refresh">` and
a link), which looks it up here as before. That is `PSRPT_PAGE_URL`, the page's main address,
whichever of its addresses the link was opened on: the links of 0.8.1 to 0.9.0 on
play.gamernova.net lead there as well.

Requests, the name as the path after the file (or `?name=`):

| Request | Answer |
|---|---|
| `GET psrpt_room_preview.php/nico` | a tiny HTML page: the preview tags, and on to the page |
| `GET psrpt_room_preview.php/nico.jpg?v=…` | the picture, `image/jpeg`; for a name the room links do not know (any more) a redirect to the page's own picture |

The edge in front of the page passes `/r/` on to the file: `https://play.controltogether.com/r/nico`
becomes `…/psrpt_room_preview.php/nico` (for gamernova.net: a second location of the
BunkerWeb services of play.controltogether.com and play.gamernova.net; everything else still
goes to GitHub Pages).
Where nothing passes it on, as on `crypto90.github.io/ControlTogether/`, the
page's `404.html` sends `/r/nico` on to `#r=nico` in the same folder: the link works,
with the page's own preview at most.

It reads the room links' folder and never writes it. The pictures it drew are kept in
a folder of its own, one per name and design, under a hash, and drawn anew when a name
is asked for again after `PSRPT_ROOM_PREVIEW_KEEP_DAYS`; a name whose link is gone loses
its picture when it is asked for. One picture is drawn at a time. It reads no address
of the caller, starts no session, sets no cookie and writes no log.

### What it needs

- PHP 8.0 or newer with GD, built with FreeType and JPEG (`gd_info()` says "FreeType
  Support" and "JPEG Support"). Without them, or without the folder below, every link
  gets the page's own picture, and only the words name the room.
- The folder `psrpt_room_preview/` next to the file, as it is here: `base.png` (the
  design without the name), `avatar.png` (the circle for the name's initial), the app's
  font at two weights (`PlusJakartaSans-Title.ttf`, `PlusJakartaSans-Text.ttf`, SIL Open
  Font License, `OFL.txt`) and their advances and kerning (`metrics.json`: GD rounds
  advances to whole pixels and reads no kerning).
- The room links' folder (`PSRPT_LINKS_DIR`, the same as `psrpt_links.php` has), readable.
- A folder PHP can write to that is **not** served to the web: `PSRPT_ROOM_PREVIEW_DIR`,
  by default `psrpt-room-previews` in the system's temporary folder. The file puts an
  `.htaccess` with `Require all denied` into it as well. It is a cache: nothing is
  lost without it.

### Settings

As for `psrpt_links.php`: a constant at the top of the file, an environment variable
of the same name, or an entry in `psrpt_room_preview.config.php` next to the file.

| Setting | Default | What |
|---|---|---|
| `PSRPT_LINKS_DIR` | system temp `psrpt-links` | the room links' folder, as `psrpt_links.php` has it |
| `PSRPT_ROOM_PREVIEW_DIR` | system temp `psrpt-room-previews` | where the pictures drawn are kept |
| `PSRPT_PAGE_URL` | `https://play.controltogether.com/` | the page people go on to (`#r=<name>` after it) |
| `PSRPT_ROOM_LINKS_URL` | `https://play.controltogether.com/r/` | where the room links are: `<name>` and `<name>.jpg` after it reach the file |
| `PSRPT_PAGE_PICTURE` | `https://play.controltogether.com/img/og.png` | the page's own preview picture |
| `PSRPT_ROOM_PREVIEW_KEEP_DAYS` | 30 | days a picture is kept unless asked for again |

### The design

`room-preview-source/source.html` is the design the project chose, drawn with headless
Chrome as `web/img/og-source.html` is for the page's own preview. `room-preview-source/render.sh`
makes `base.png`, `avatar.png`, the two font files and `metrics.json` from it and from
`gui/res/fonts/PlusJakartaSans.ttf` (it needs Chrome and Python with fontTools);
`render.sh reference nico out.png` draws the whole picture for a name as Chrome does,
to hold the server's against. The file draws the name with GD as the design places it:
a long name gets a smaller title (at most two lines), the circle and the title centred
on each other. After a change of the design, raise `PSRPT_ROOM_PREVIEW_DESIGN` in the
file: the picture's address (`?v=`) changes, and chat apps fetch it again.

`php psrpt_room_preview.php draw nico nico.jpg` draws the picture for a name without
asking the room links.

### Trying it

`php test/server/room-preview.test.php` starts PHP's own server with copies of both
files, claims a room link and goes through the preview, the picture, names nobody has,
what is no name at all, a link whose support ended and a server that cannot draw.
