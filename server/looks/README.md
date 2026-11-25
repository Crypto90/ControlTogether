# Looks and supporter keys for supporters and buyers

`psrpt_looks.php` hands the project's own looks for the stream scenes
([docs/stream-scenes.md](../../docs/stream-scenes.md)) to their owners through the app
([docs/supporters.md](../../docs/supporters.md)). In **Settings → Stream scenes → Look**,
the app shows the looks released so far, with their previews, under **From the project**:
- A supporter installs one with a click. The app fetches the pack with their supporter key.
- A buyer redeems the code from the e-mail of their Ko-fi order (**Redeem a code**, in the same
  group). The looks it covers can then be installed with a click on that computer.
- Everybody else sees the same list and gets a look in the shop on Ko-fi.

A look is released on a day of its own, so that a new one comes every week.

A code can also carry a **membership** bought on Ko-fi (see [Memberships](#memberships)): the
installation that redeems it gets a supporter key from a pool the project signed ahead, and the
app asks for the next key by itself while the membership runs. The project's private key is never
on the server.

A pack goes only to a valid **supporter key**, or to an installation of the app that redeemed a
**code** covering that look:
- The file checks a key with the project's public key alone, the way the app and the room links
  do (`coplay/include/coplay/supporter.h`). There is no database of supporters and no account.
  Keys that ran out or were withdrawn (`PSRPT_SUPPORTER_REVOKED`) get nothing.
- A code comes from the project's shop: the shop's webhook on the project's website makes one for
  each Ko-fi order of looks and e-mails it to the buyer. It works on up to three installations
  (`PSRPT_LOOKS_OWNERS_PER_CODE`): each installation of the app makes an **owner token** of its own
  once (32 random bytes) and sends it with the code. The server then hands that installation the
  code's looks for its owner token alone, also when a look was removed and is installed again.

What it keeps: no IP addresses, no keys and no log of its own.
- A count per key or installation and day (UTC), stored under a hash, for the day's limit
  (`PSRPT_LOOKS_PER_KEY_DAY`, 60: every look twice over). After that the key or the installation
  gets 429 until the next day, and counts older than yesterday are cleared by themselves.
- For each code: the looks it covers, a hash of the order's id, when it was made, and hashes of the
  owner tokens that redeemed it. Never the code itself, an e-mail address or a name.
- For each membership: its tier, how many places it pays for and until when, its pool ids and the
  hashes of the owner tokens on each, under a keyed hash of the buyer's e-mail address (with a keyed
  hash of the Ko-fi name). The shop's webhook makes those hashes; the address itself is never stored.
  A membership is forgotten 90 days after its paid time.

Web pages are refused, since only the app asks.

Every pack it hands out carries whom it was fetched for: a field `"licensee"` in front of the
pack's JSON, with the key's id, or with `o-` and 16 hex digits of a hash of the order behind the
code. If a pack turns up in public, it names the key to withdraw, or the order (`find` below). The
app keeps that field with the installed look.

The app uses `https://gamernova.net/api/psrpt_looks.php`, and sends the key and its owner token
only there, never to a server of somebody else's.

## The looks folder

`PSRPT_LOOKS_DIR` holds, next to each other:

| File | What |
|---|---|
| `looks.json` | the list: `{"looks":[{"id":"neon-night","name":"Neon Night","version":1,"from":"2026-12-01","kofi":"70827d3b8c"}, ...]}` |
| `<id>.psrptpack` | the pack |
| `<id>.jpg` | its preview, 640 × 360 (optional) |

- **`from`** is the day (UTC) from which the look is listed and handed out. Leave it out to
  release a look at once.
- **`kofi`** is the code of the look's item in the Ko-fi shop: the end of its address
  `ko-fi.com/s/<code>`. The shop's webhook finds the looks of an order by it, and the app opens
  that item for whoever has neither a key nor a code for the look. Leave it out for a look that is
  not sold on its own.
- A look before its day, or one without its pack, is not listed. Its preview and its pack are
  not served either.
- **`version`** goes up with a newer pack of the same look. The app then offers **Update** to
  whoever has the older one.
- The folder must not be served to the web. The file puts an `.htaccess` with
  `Require all denied` into it as well.

To release a new look: copy its pack and preview into the folder, and add its line to
`looks.json` with the day and its Ko-fi item's code.

## The codes folder

`PSRPT_LOOKS_CODES_DIR` (unless set, `codes` in the looks folder) holds the codes. Unlike the packs
they cannot be made again: **keep this folder and back it up.** A lost code file is a buyer whose
looks no longer install on a new computer.

| File | What |
|---|---|
| `<sha256 of the code>.json` | `{"v":1,"looks":["neon-night"],"order":"<sha256 of the order id>","created":<Unix time>,"owners":["<sha256 of an owner token>", ...]}` |
| `owners/<sha256 of an owner token>.json` | `{"codes":["<sha256 of a code>", ...]}`: the codes that installation redeemed |
| `members/<name>.json` | a membership (below); `<name>` is a keyed hash of the buyer's e-mail address |
| `pool.txt` | the supporter keys signed ahead (`PSRPT_SUPPORTER_POOL`) |
| `pool-used.txt` | every pool id ever given to a membership, one per line: an id is never given twice |

A code with a membership has `"member":"<name>"` too.

A code is 16 of 32 letters and digits (no 0, 1, I or O), `XXXX-XXXX-XXXX-XXXX`: 80 bits from the
system's random source. Guessing one is no way in, and the edge's limit per address stands in front
of anybody who tries; the file reads no addresses itself.

For whoever runs it, on the server's command line (it reads the same settings). Run it as the
web server's user, so that the server can still write the code's file when it is redeemed (on
gamernova.net's Docker servers: `docker compose exec -u www-data web bash -c "cd /var/www/html && php api/psrpt_looks.php …"`):

```bash
php psrpt_looks.php issue <order> <look id> [<look id> ...]   # a new code for these looks, printed
php psrpt_looks.php find <o-... | order>                      # the codes behind a stamp or an order
php psrpt_looks.php pool                                      # ids left in the pool, and how far its keys reach
php psrpt_looks.php member <supporter id>                     # the membership that has this id
php psrpt_looks.php revoke <supporter id>                     # ends it and withdraws its ids
```

- **A buyer's e-mail got lost:** `issue` with the Ko-fi transaction id of their order and the looks,
  and send them the code. Its packs name the same order as the first code's.
- **A pack turned up in public:** `find` with its `licensee` (`o-…`) shows the code's file; the
  order is the one whose transaction id `find` also leads to. **Deleting the code's file withdraws
  it**: none of its installations gets that look again.
- **A supporter key turned up in public, or a payment was taken back:** `revoke` with its id ends
  the membership and writes its ids into the file of withdrawn keys (`PSRPT_SUPPORTER_REVOKED`),
  which every server of the project reads.

## Memberships

A membership is paid by the shop's webhook (`psrpt_looks_member_pay()`): a number of **places** for
a number of days, counted from its paid time or from now, whichever is later. Supporter and Streamer
have one place, a venue one per console. Each place gets an id of the pool that was never given
before.

| `members/<name>.json` | |
|---|---|
| `tier`, `want` | the tier's name and how many places it pays for |
| `until` | paid until (Unix seconds) |
| `name` | a keyed hash of the Ko-fi name, for the operator's lookups |
| `places` | `[{"id":"<supporter id>","until":<Unix seconds>,"owners":["<sha256 of an owner token>", ...]}]` |

- **The key** of a place is the pool key of its id that runs out first, but not before the place's
  paid time. A month's key runs until the 8th of the next month, so a renewal a few days late
  breaks nothing.
- **Installations:** one place takes up to `PSRPT_LOOKS_OWNERS_PER_CODE` (3) installations; a
  membership of more places takes one installation for each.
- **A lower tier** keeps the places beyond its number until their own paid time runs out; then they
  go, and their installations share the one that is left.
- **An empty pool:** a place without an id waits, and gets one the next time it is asked for once
  the pool has more. **A short pool:** a place paid beyond the pool's last month gets its last key,
  and the file leaves a mark (`pool-short`) for the operator, which goes once the pool reaches
  further.
- **The end:** after the paid time, redeeming and renewing answer `"member":"ended"`, and the app
  keeps its key until it runs out. 90 days after the paid time the membership is forgotten
  (`psrpt_looks_members_sweep()`); its ids are never given again, so the room link of a supporter
  who comes back within those 90 days stays theirs.

**The pool** is the file `supporter-keys pool` writes (`coplay/tools/supporter-keys.cpp`), one line
per key: `<id> <YYYY-MM> <expiry, Unix seconds> <key>`. Its keys are valid keys: keep it private, and
back it up with the codes folder, since the memberships point into it. To give it more ids or months,
run the tool again on the same file (its lines stay) and upload it over the old one; a new file with
other ids would leave the memberships' ids without keys.

## Settings

Each one is a constant at the top of the file, or an environment variable of the same name, or an
entry in `psrpt_looks.config.php` next to the file that returns them as an array. An environment
variable wins over the file, and the file over the constant.

| Setting | Default | What |
|---|---|---|
| `PSRPT_LOOKS_DIR` | (none) | The looks folder; without it the file answers 503 |
| `PSRPT_SUPPORTER_PUBKEY` | (none) | The project's public key (base64url); without it no key gets a pack |
| `PSRPT_SUPPORTER_REVOKED` | (none) | A file of withdrawn supporter ids, one per line (the same as the room links') |
| `PSRPT_LOOKS_PER_KEY_DAY` | 60 | Packs one key, or one installation with codes, may fetch per day (UTC) |
| `PSRPT_LOOKS_CODES_DIR` | `codes` in the looks folder | The codes folder: keep it, back it up |
| `PSRPT_LOOKS_OWNERS_PER_CODE` | 3 | Installations one code works on (one place of a membership) |
| `PSRPT_SUPPORTER_POOL` | `pool.txt` in the codes folder | The supporter keys signed ahead |

Another file of the project's own can use its functions without answering a request: it defines
`PSRPT_LOOKS_LIBRARY` and includes the file. The shop's webhook does that to make its codes
(`psrpt_looks_code_create()`), to find the looks of an order (`psrpt_looks_list()`), to pay
memberships (`psrpt_looks_member_pay()`) and to see the pool (`psrpt_looks_pool_state()`).

## Protocol

```
GET  ?v=1                  {"v":1,"ok":true,"looks":[{"id","name","version","size","from","preview","kofi"}]}
GET  ?v=1&preview=<id>     image/jpeg
POST v=1 action=get id=<id> key=<supporter key>
POST v=1 action=get id=<id> owner=<owner token>
                           the pack (application/octet-stream), or {"v":1,"ok":false,"error":"..."}
POST v=1 action=redeem code=<code> owner=<owner token>
                           {"v":1,"ok":true,"looks":["neon-night", ...]}, or {"v":1,"ok":false,"error":"..."};
                           a code with a membership adds "member" ("active", "ended", "waiting" or "full"),
                           and while it is active "key" and "until" (paid until, Unix seconds)
POST v=1 action=renew owner=<owner token>
                           {"v":1,"ok":true,"member":"active","key":"psrpt-s1...","until":<Unix seconds>},
                           "member":"ended" or "waiting", or 404 when no membership was redeemed there
```

The app asks with `renew` at its start and once a day while its key from a code runs out within 10
days, and stores the key it gets as its supporter key. A key typed in by hand is never renewed.

An owner token is 32 random bytes in base64url without padding (43 characters).

## Tests

`php test/server/looks.test.php` starts PHP's own server with a copy of the file, a key pair of
its own and a looks folder. It checks:
- the list and the previews for everybody;
- the pack only for a valid key, stamped with the key's id;
- that forged, expired and withdrawn keys get nothing;
- the day's limit per key and per installation;
- codes made with `issue` and found with `find`; that a code redeems on up to three installations
  and refuses a fourth; that unknown and malformed codes and tokens are refused;
- the pack for an installation only for the looks its codes cover, stamped with the order;
- that a deleted code file withdraws the code, and that the codes folder keeps no code, token or
  order id;
- memberships: the key of the month that covers the paid time, three installations on one place and
  one each on a venue's four, a renewal's later key, a lower tier, a lapsed membership, an empty and
  a short pool, `pool`, `member` and `revoke`, ids never given twice, and that a membership is
  forgotten 90 days after its paid time;
- that a look before its day stays hidden;
- that no other file of the folder is handed out;
- that web pages are refused.
