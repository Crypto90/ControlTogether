# Room links

`psrpt_links.php` keeps the room links of supporters: an address of one's own,
such as `https://play.gamernova.net/#r=nico`, that always leads to the session
the supporter hosts right now, whatever invite it has ([docs/supporters.md](../../docs/supporters.md)).

While a supporter with a room link hosts, their app sends the session's invite
here: when the session starts, when it gets a new invite, and every five minutes
(`PSRPT_LINKS_REFRESH_MS`); when it ends, the app takes it back. Whoever opens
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
    'PSRPT_LINKS_ORIGINS' => 'https://play.gamernova.net,https://crypto90.github.io',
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
`{"v":1,"ok":true,"name":"nico","live":true,"invite":"psrpt://...","web":"https://...","since":...}`,
or `"live":false` while nobody hosts on it, 404 for no such link and 410 when the
support behind it has ended.

A host: `POST` with `v=1`, `action=set` (`name`, `key`, `invite`, optional `web`),
`action=clear` (`name`, `key`) or `action=check` (`name`, `key`: whether the name
is free or already this key's). The top of the file has the details.

## Trying it

`php test/server/links.test.php` starts PHP's own server with a copy of the file,
makes a key pair of its own and goes through claiming, reading, refreshing,
moving, names, keys that ran out or were withdrawn, and pages from elsewhere.
