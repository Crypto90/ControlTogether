# The meeting point

`psrpt_meet.php` lets friends join a ControlTogether session whose host has
no forwarded port. Host and guest each leave a short sealed note with their
addresses here, read the other's, and then connect to each other directly.
Nothing of a session passes through this file: no picture, no sound, no
controller. How the whole thing works is in
[docs/nat-traversal.md](../../docs/nat-traversal.md).

The app uses `https://gamernova.net/api/psrpt_meet.php` unless a user enters
another address under Settings → Network & invites → Meeting point. You only need this folder
if you run that one, or want one of your own.

## What it needs

- PHP 7.4 or newer behind any web server, with HTTPS. No database, no
  extensions beyond what PHP ships with.
- A folder PHP can write to that is **not** served to the web. By default
  `psrpt-meet` in the system's temporary folder; set `PSRPT_MEET_DIR` (as an
  environment variable, or the constant at the top of the file) for another. Best
  one that outlives a restart of the web server and its container, because whose
  room is whose is kept there, too (below).
- One web server instance. The notes are files on that machine; two servers
  behind a load balancer would each know half of them. (For that, the storage
  part of the script, about 60 lines, is the piece to replace with a database.)

Load: a sharing host asks every 3 seconds, a guest a handful of times while it
connects. A request is about 400 bytes and takes a file lock, a read and a
write. A room is a file of a few hundred bytes that is swept ten minutes after the
last note in it, or once nobody is in it and the server is full. Raise
`PSRPT_MEET_POLL_MS` to slow all hosts down if the server ever gets busy; the apps
follow it.

## Installing

1. Copy `psrpt_meet.php` to the web server, for example as
   `https://example.org/psrpt_meet.php`.
2. Open that address in a browser. It answers:

       psrpt-meet 1
       info ControlTogether meeting point. Nothing to see here: the app talks to it.

3. Run the self-test against it (37 checks, leaves only notes that expire):

       server/meeting-point/selftest.sh https://example.org/psrpt_meet.php

4. In the app: Settings → Network & invites → Meeting point → Use my own… →
   `example.org/psrpt_meet.php`.
   Invites made after that carry the address (`...?meet=example.org/psrpt_meet.php`),
   so friends need not enter anything.

Without an argument, `selftest.sh` starts PHP's built-in server and tests the
file in this folder (41 checks, including that notes expire).
`php test/server/meet.test.php` checks the limits below the same way.

## What to tell a reverse proxy or web application firewall

- **Method and body:** `POST`, `application/x-www-form-urlencoded`, under 2 KB.
  `GET` is answered with 200 and one line of text.
- **Rate limit:** per client address, allow at least 2 requests per second.
  Several players behind one address (a household, a carrier's shared IPv4
  address) each need their own share, so more is better.
- **The client's address:** a proxy that does not pass it on as the connection's
  own is named in `PSRPT_MEET_CLIENT_HEADER` (`X-Real-IP`, `X-Forwarded-For`).
  Without it the limits below are off, because connections from a private
  address are most likely the proxy, and so everybody.
- **No bot challenge** (JavaScript, cookie or captcha) on this path: the client
  is an app, not a browser. It sends `User-Agent: ControlTogether/<version>`.
- **Status codes:** malformed requests get 400. Everything an honest app can
  cause is answered with 200, including "this version is unknown to me", so that
  a proxy that bans addresses after a number of 4xx answers only ever bans what
  deserves it. 503 means "no room left" or "cannot write".
- **Caching:** none. The script sends `Cache-Control: no-store`.

The app is careful on its side: after a failed request a host waits 3 seconds,
then twice as long each time up to 5 minutes. An endpoint that is missing or
down sees a few requests per minute and app, not one every 3 seconds.

## Whose room it is, and what one address may take

The invite of a public room is on the list for everybody. So a host's app also
sends a token of its own (`token=`, 32 hex digits), another one for each room, that
nobody else has:

- While a fresh note of a host with a token is here, no other host's note is taken
  in that room. The others are told `taken 1`, and learn nothing of the guests who
  want to join. The app says so to its host, who can make a new invite.
- The room is kept for that host after its last note for as long as it was there, half a
  minute at least and ten minutes at most (`PSRPT_MEET_OWNER_TTL`, 600 seconds), so that
  a short outage of its line or of this server does not give it to whoever asks next. An app waits up to five minutes
  between two tries. Guests get no note of it in that time, and it counts as no session.
  A host that comes back finds its room its own, also from another address.
- An app that lost its token (installed anew, say) but still has the invite gets the
  room again as soon as its old note is gone, half a minute, when it comes from the
  address of that note; from another address, or behind a proxy nobody has named, only
  after that time. A new invite works at once.
- A host of an older app (no token) is not pushed out either; only a host with a
  token has the room to itself. When the older app restarts, its new note takes the
  place of its old one, which came from the same address (told by the hash below; from
  another address, or behind a proxy nobody has named, a second start within half a
  minute may have to wait that long).
- The host keeps its token over restarts, so that it finds its room its own.

What this does not do: a guest cannot tell the host from somebody else with the
invite who was here first. Only a key of the host's own in the invite ends that.

Limits, so that one address does not fill the server or a room:

- `PSRPT_MEET_ROOMS_PER_ADDRESS` (60; `0`: no limit): new rooms one address may
  open in ten minutes, and as many from before that it may keep in them. A room is
  opened when a session starts, or by a guest who comes before the host. In each ten
  minutes (by the clock) it counts once more, for its host, or for a guest while no
  host is there; beyond the limit the note is not taken until the next ten minutes.
  So the rooms of one address do not add up: it has about 120 with notes here at most
  (180 for the half minute until older notes are gone). A guest is never refused where
  the host is. Of an IPv6 address the first 64 bits count, and four
  times as many rooms for the first 48.
- A note opens a room only if it is as long as a sealed one.
- When there are `PSRPT_MEET_MAX_ROOMS` (5000), those that are only kept for hosts who
  are away make place first.
- Of the ten guests' notes in a room, the address with the most of them makes room
  first, so that one address does not take every place.

## Friends in a web browser

Friends can also join from a web browser, without the app
([docs/web-guests.md](../../docs/web-guests.md)). The page they open talks to
the meeting point like the app does, with the same requests. One thing is
different: the page is served from another address, and a browser only lets it
read the answers if they carry the header `Access-Control-Allow-Origin`.

- If nothing in front of the script adds that header, set `PSRPT_MEET_CORS` to
  `*` (as an environment variable, or the constant at the top of the file).
  That is safe here: the script uses no cookies, and a note is of no use to
  anybody without the invite.
- If your reverse proxy already adds it for the whole site, leave the setting
  empty. Two such headers count as none, and browsers would be locked out.
- No bot challenge and no cookie wall on this path, as above: the page's
  requests are made by a script, not by a person clicking.

`selftest.sh` says at its end whether a web page could use the meeting point
it tested. The app itself does not care about any of this.

**Which pages may use it.** `PSRPT_MEET_ORIGINS` lists the pages, as origins
separated by commas (`https://example.org, https://example.net`). A browser
says which page a request comes from, and one from any other page is answered
with 403. Empty (the default) lets every page in. The app sends no origin and is
never refused by this. Set it when your meeting point is meant for your own page
only: another project's page then runs its own.

**Settings in a file.** Every setting can also go into `psrpt_meet.config.php`
next to the script, which returns them as an array
(`<?php return ['PSRPT_MEET_ORIGINS' => 'https://example.org'];`). An
environment variable wins over the file, the file over the constant in the
script, so a newer `psrpt_meet.php` replaces the old one as it is.

## Counting the day's sessions

Off unless `PSRPT_MEET_STATS_DIR` names a folder (not reachable from the web).
Then the script keeps one small file per day there, `meet-YYYY-MM-DD.json` (UTC):

```json
{"v":1,"day":"2026-12-20","sessions":42,"guests":97,"peak":6,"telling":30,"joined":12,
 "friends_in":19,"friends_out":2}
```

- `sessions`: sessions that began here: a host's note in a room where no host's
  note was, also when nobody ever joins. An app of 1.4 or newer says when it goes on
  with a room (the computer slept, the line was gone for over 30 seconds), and that is
  no session more; an older one counts again. Public rooms are among them (they always
  use the meeting point).
- `guests`: tries of guests to get in while their host was here, each once: also those
  who were turned away or whose router could not connect, and a friend who comes back
  counts again. It is no number of people who played.
- `peak`: the most sessions here at once, counted whenever one began.
- `telling`: the `sessions` whose app says how it went on (1.4 or newer). The next three
  are about these only.
- `joined`: rooms that at least one friend got into.
- `friends_in`: friends who got in, each once per room, however often they come back.
- `friends_out`: times a friend found a room and could not get in through the two routers
  (at most once in ten minutes per room).

A host's app adds these to the note it posts anyway: `again=0|1` (the room goes on),
`in=` and `out=` (since it last said so, at most 16 at once) and `first=1` with the room's
first friend. Anybody can post such numbers, as anybody can open a room: they are
for seeing a trend, not for accounting.

The project's own builds open no rooms here: the emulator's picture of a shared device
(`mobile/android/scripts/ui-pictures.sh`) runs without a meeting point. Until 19 December
2026 it did not, and most `sessions` of those days are these builds.

Numbers only: no room, note, id or address goes into the file, and nothing about
a single session can be read from it. Sessions whose hosts switched the meeting
point off, and those of apps that use another meeting point, are not counted.
The files are not removed; one takes under 100 bytes.

## What it stores, and what it can see

- Stored: per room a list of `id`, `role`, sealed note and time, for 30 seconds
  after the note was last posted; older ones are handed to nobody and go with the next
  post in the room or with its file. Next to them which host the room is kept for and
  since when it is there, for ten minutes at most. No IP addresses, no names, no log. With `PSRPT_MEET_STATS_DIR` set, also
  the day's counts (above): numbers only.
- The notes are sealed with a key derived from the invite; the script cannot
  open them. The room name is derived from the invite's key in one direction
  only and is of no use for joining.
- For the limits, and for an older app that restarts: how many rooms an address
  opened and kept in these ten minutes, and next to each note, under a keyed hash of
  the address that changes every day. Of a host's token only a hash.
- Like any web server it sees the IP address a request comes from, and the web
  server in front of it may log that as it logs everything else.
- It cannot join a session, and it cannot make anybody send packets anywhere:
  for both it would have to write a valid note.
- Everybody with the invite can open the notes a guest reads. The token keeps the
  host's place for the host, no more.

## On gamernova.net

What is specific to the site this project uses by default (checked against its
infrastructure notes on 2026-11-20):

- **Where:** `api/psrpt_meet.php` in the website's document root. BunkerWeb on
  the edge already gives `^/api/.*\.php` the higher rate limit (60 requests per
  second per address), ModSecurity is off for the site, `POST` is allowed, and
  only 400, 405 and 444 count towards a ban, which this script only sends for
  malformed requests. Nothing has to change there.
- **One web container** serves the site, so the file storage fits. The
  container's temporary folder is emptied when it is rebuilt. The notes are back
  with the hosts' next posts, but whose room is whose is forgotten. `PSRPT_MEET_DIR`
  set to a folder that is kept, as the day's counts have one, keeps that too.
- **The site's own rules for a new public entry point** apply if the file goes
  into the website's repository rather than being copied next to it: a row in
  the threat model (public `POST` without a session, so also in the register of
  CSRF exemptions), a line in the architecture overview (a new poll loop from
  outside), and the privacy note above (no personal data is stored; IP
  addresses only in the web server's usual log).
- **Web browsers:** BunkerWeb adds `Access-Control-Allow-Origin: *` for the
  whole site, so `PSRPT_MEET_CORS` stays empty there. `api/psrpt_meet.config.php`
  sets `PSRPT_MEET_ORIGINS` to this project's page and the site itself: the
  servers there are for this project's app and page, and a fork's page brings
  its own (README.md, "Forks and your own servers").
- **Limits per address:** Apache takes the client's address from BunkerWeb's
  header (as the room list's limit needs it), so `PSRPT_MEET_CLIENT_HEADER` stays
  empty there.
- **The day's counts:** `api/psrpt_meet.config.php` sets `PSRPT_MEET_STATS_DIR`
  to `psrpt_stats_data/` in the document root (kept like the site's other data,
  closed to the web); the site's admin panel shows them in its
  ControlTogether tab.
- **STUN:** the app asks Google's and Cloudflare's STUN servers by default. The
  site runs its own (`turn.gamernova.net:3478`); a user can enter it under Play
  Together → STUN server. With a single server the app can no longer tell
  which kind of router it is behind, because that takes two answers.

## Trying it with a friend

What one machine cannot prove is how real routers behave.

1. Host: make sure **no** port is forwarded for the app (remove the rule for
   UDP 9410, or try from a connection that never had one). Start sharing and
   open the stream menu (Ctrl+O / ⌘O). Under the buttons it says either
   "Friends over the internet can join without a forwarded port, through the
   meeting point", or what stands in the way.
2. Send the Internet invite to a friend on another internet connection, who
   joins as usual. It takes up to about five seconds longer than with a
   forwarded port.
3. If it fails, the guest's message says which case it was: the host was not
   at the meeting point (not sharing, or the meeting point cannot be reached
   from the host), or the host was found but the two routers did not let the
   connection through. The second one is the limit of this technique; mobile
   networks and some fibre connections are like that. Forwarding the port, or a
   mesh VPN such as Tailscale, still works then.

The session logs on both sides (`log` folder of the app's data folder) say
"joined through the meeting point" or "joined under the address in the invite",
and on the host "A friend is on the way in through the meeting point".

Without a second connection, `coplay-sim` plays both sides on one machine with
simulated routers in front of them:

    php -S 127.0.0.1:8765 -t server/meeting-point &
    build/coplay/coplay-sim host video.h264 --closed --no-address --stun off --meet http://127.0.0.1:8765/psrpt_meet.php
    build/coplay/coplay-sim guest 'psrpt://-/<key>' --closed --stun off --meet http://127.0.0.1:8765/psrpt_meet.php
