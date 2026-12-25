# Viewer queues

`psrpt_queue.php` keeps streamers' viewer queues (see [docs/viewer-queue.md](../../docs/viewer-queue.md)):
a streamer turns on **Viewer queue** while live, viewers open the streamer's link and get in line,
and the streamer's app calls them in turns into the room.

The file is only a mailbox. It keeps who waits (each viewer holds its place with a token of its own and
gets a short code to type as `!join CODE` in the streamer's Twitch chat) and the streamer's last word:
the order, who is called with which one-time ticket and invite, and what each may use (microphone,
webcam, chat). Everything is decided in the streamer's app. A viewer never talks to the streamer, gets
no picture while waiting, and learns nothing about the streamer's address: the invite it gets when
called leads through the streamer's relay.

The apps use `https://gamernova.net/api/psrpt_queue.php` (`PSRPT_SERVER_BASE` in the top `CMakeLists.txt`,
`DEFAULT_QUEUE_URL` in `web/js/servers.js`). You only need this folder if you run that one, or want one
of your own.

## What it needs

- PHP 7.4 or newer with `mbstring`, behind any web server, with HTTPS. No database.
- A folder PHP can write to that is **not** served to the web. By default `psrpt-queue` in the system's
  temporary folder; set `PSRPT_QUEUE_DIR` for another.
- One web server instance: a queue is a folder on that machine.

Load: the streamer's app syncs every 2 seconds (`PSRPT_QUEUE_SYNC_MS`), each viewer asks every 3 seconds
(`PSRPT_QUEUE_POLL_MS`). A queue of 100 viewers is about 35 small requests a second. Each viewer is a
file of its own (a few hundred bytes) that only its viewer touches; the streamer's word is one file of
a few kilobytes. A viewer not heard for 60 seconds leaves the line, a queue whose streamer is not heard
for 60 seconds goes, with everything in it.

## Installing

1. Copy `psrpt_queue.php` next to the other files, for example as `https://example.org/psrpt_queue.php`.
2. Open that address in a browser. It answers:

       {"v":1,"ok":true,"info":"ControlTogether viewer queues, version 1"}

3. Build the apps with `-DPSRPT_SERVER_BASE=https://example.org/` (the queue is found next to the
   other files there), and the page with `DEFAULT_QUEUE_URL` in `web/js/servers.js`.

Settings go in `psrpt_queue.config.php` next to it (`<?php return ['PSRPT_QUEUE_DIR' => '/var/lib/psrpt-queue'];`)
or as environment variables; the top of the file lists them all: `PSRPT_QUEUE_MAX` (queues at once, 200),
`PSRPT_QUEUE_PER_ADDRESS` (queues one address may have open at once, 5; 0 for no limit; of an IPv6 address the
first 64 bits count, and four times as many queues for the first 48), `PSRPT_QUEUE_MAX_ENTRIES` (viewers in
one line, 300), `PSRPT_QUEUE_JOINS_PER_HOUR` (new places one address may take in an hour, 30), `PSRPT_QUEUE_ORIGINS` (pages that may use it from a browser),
`PSRPT_QUEUE_CORS`, `PSRPT_QUEUE_CLIENT_HEADER`.

Behind a reverse proxy that does not pass the client's address on as the connection's own, name its header
in `PSRPT_QUEUE_CLIENT_HEADER` (`X-Real-IP`, `X-Forwarded-For`). Without it everybody counts as one address
for the new places; the limit of open queues is off for connections from a private address then.

## The requests

All `POST` form fields with `v=1`, answered with JSON. What an honest app can cause is answered with 200
and `"ok":false` with a `code` (`gone`: no such queue any more, `closed`: nobody new gets in line,
`full`, `out`: this viewer is not in line any more, `rate_limited`: too many open queues from one
address), so that a proxy never bans anybody for errors. Before a streamer hears `full`, queues whose
streamers are gone are cleared away.

| action | who | fields | answer |
|---|---|---|---|
| `open`, `sync` | streamer | `queue` (16 hex), `token` (32 hex), `state` (JSON) | `poll`, `entries` (id, code, name, kind, ready, joined, age) |
| `close` | streamer | `queue`, `token` | |
| `join` | viewer | `queue`, `entry` (16 hex), `token` (32 hex), `name`, `kind` (`browser`, `app`, `phone`), `ready` | `code`, `poll` |
| `poll` | viewer | `queue`, `entry`, `token`, `ready` | `you`, `line`, `queue`, `poll` |
| `code` | viewer | `queue`, `entry`, `token` | `code`, `poll` |
| `leave` | viewer | `queue`, `entry`, `token` | |

The first `open` or `sync` with a token makes the queue that token's; nobody else speaks for it until it
has been quiet for a minute. The streamer's `state` holds `title`, `host`, `twitch`, `seats`, `round`,
`ends` (milliseconds left in the round, 0 without a limit), `open`, `only_twitch`, `chat` (the streamer's app reads
`!join CODE` in its Twitch chat; without it the pages show no code), `count`, `playing`
and `next` (names), and `entries`: for each viewer its place `p`, state `s` (`wait`, `next`, `called`,
`playing`, `missed`, `done`, `removed`), name `n`, `tw` (proven by Twitch chat), `c` (the code the app
knows the place by, from 1.4.7), rights `r` (`m`, `c`, `h` for microphone, webcam, chat, `-` for not), and
for a called one its ticket `t` and invite `i`.
With `code` a viewer whose place has a name from the chat that is not its own gets a new code in place of the used one,
and keeps the place; `new_code` in its `poll` says whether it can. The name in `state` counts only for the code in `c`. An
app that does not send `c` learns of no new codes, so with it the code stays as it is.
A viewer's `poll` gets only its own entry, the ticket only while it is called. `‹` and `›` stand for `<` and
`>` in every name and in `title`, so that no app finds a tag in them.

## What it stores, and what it can see

Names as viewers typed them or as the streamer's app proved them from its chat, the codes, the
streamer's word, and when each viewer was last heard (a file's time). No addresses: the limit of new
places per address counts under a keyed hash of the address that changes every day, kept for an hour,
and the limit of open queues under one that is kept with the queue and goes with it.
A ticket only works once, for the streamer's room, for a minute; the invite leads through the
streamer's relay.

## On gamernova.net

Next to the meeting point, as `api/psrpt_queue.php`, with what the meeting point's note says there
(BunkerWeb's rate limit for `^/api/.*\.php`, one web container, the temporary folder, CORS from
BunkerWeb). `api/psrpt_queue.config.php` lets only this project's page and the site use it from a
browser (`PSRPT_QUEUE_ORIGINS`). In the website's repository a new public entry point needs a row in the
threat model (public `POST` without a session), a line in the architecture overview (a new poll loop)
and the privacy note above.

## Trying it

    php test/server/queue.test.php

starts the file on a free port of this machine and checks it the way the apps use it.
