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

A buyer can always get their purchase back by themselves, with the **e-mail address** of the Ko-fi
order, never with the code alone (see [Getting a purchase back](#getting-a-purchase-back)): a new
code for a lost one, a code moved to a new computer when its six places are taken, and a
computer that gives up its places before it is sold or reset. A code that went round still gets
nobody past its six installations.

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
  each Ko-fi order of looks and e-mails it to the buyer. It works on up to six installations
  (`PSRPT_LOOKS_OWNERS_PER_CODE`), ControlTogether's and CryptoPad's alike, so three computers with
  both apps: each installation of either app makes an **owner token** of its own
  once (32 random bytes) and sends it with the code. The server then hands that installation the
  code's looks for its owner token alone, also when a look was removed and is installed again.

What it keeps: no IP addresses, no keys and no log of its own.
- A count per key or installation and day (UTC), stored under a hash, for the day's limit
  (`PSRPT_LOOKS_PER_KEY_DAY`, 60: every look twice over). After that the key or the installation
  gets 429 until the next day, and counts older than yesterday are cleared by themselves.
- For each code: the looks it covers, a hash of the order's id, when it was made, hashes of the
  owner tokens that redeemed it and when it last saw each of them (to the day), and the **mail
  mark** of the order's e-mail address: a keyed hash of it (HMAC-SHA256 with `PSRPT_LOOKS_MAIL_KEY`),
  made by the shop's webhook. While a move waits: a hash of its number. Never the code itself, an
  e-mail address or a name.
- For each e-mail address that asked for a new code, and each code a number was sent for: a count
  for the day under a hash, for the limits, cleared after a day.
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
| `looks.json` | the list: `{"looks":[{"id":"neon-night","name":"Neon Night","version":1,"from":"2026-12-01","kofi":"70827d3b8c","hint":"Rain on a city that never sleeps."}, ...]}` |
| `<id>.psrptpack` | the pack |
| `<id>.jpg` | its preview, 640 × 360 (optional) |
| `<id>-tease.png` | its tease: a PNG of at most 12 × 7 pixels and 2 KB, made with the pack (optional); also a look's skin's, under the skin's id |

- **An id** has at most **16** letters (`a-z`, `0-9`, `-`) in every list (`looks.json`, `skins.json`,
  `plates.json`, `emotes.json`, `entrances.json`): a look's skin, nameplate and entrance share its id, and a
  whole set worn with its three ownership proofs must fit a guest's Hello in one packet with the longest
  name (17 letters just fit, 18 do not; coplay's test holds it). A longer id is left out of its list, with a
  line in the server's log saying so (`PSRPT_LOOKS_WORN_ID_MAX`).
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
- **`hint`** is one line of at most 80 characters about the look that **never names it**, told
  before its day (see [The next look](#the-next-look)). A hint over 80 characters, over more than
  one line, or with the look's name or id in it (as words in any case, or a name of several words
  run together) counts as none.
- **`accent`** is the look's accent colour, `#rrggbb`: the list hands it to the app as
  `"colors":{"accent":…}` of a released look, so the card of a look not installed yet wears its
  ribbon and glow in its own colour. A look's accent is never sent before its day.
- **`upright`**, `{"x":0.6,"top":true}`, says which part of the look's wide picture stands in the upright
  picture of a live stream (docs/live-streaming.md): `x` the part of its width in the middle (0 to 1), `top` that
  its art hangs from the upper edge. Without it the art stands on the right. Sent for released looks only; a pack
  may say the same itself (`"upright"` in the `.psrptpack`), which goes before the list.
- **`<id>-tease.png`** is made by the looks' build with the pack: the look's picture shrunk to at
  most 12 × 7 pixels, a blur of its colours and nothing more. One over 2 KB
  (`PSRPT_LOOKS_TEASE_BYTES`), larger than 12 × 7, or not a PNG is left out.
- The folder must not be served to the web. The file puts an `.htaccess` with
  `Require all denied` into it as well.

To release a new look: copy its pack, preview and tease into the folder, and add its line to
`looks.json` with the day, its Ko-fi item's code and its hint. Put it there a week ahead: the
looks released so far tell the next one's day and hint from then on.

### The next look

The list (`GET ?v=1`) also says what comes next, ahead of its day, as `"next"`:

```json
{"v":1,"ok":true,"looks":[...],"next":{"from":"2026-12-11","hint":"Paper, string and a windy hill.","tease":"iVBORw0KGgo..."}}
```

- It is the **soonest look after today** (UTC) whose pack is in the folder and that has a hint;
  of two on the same day, the first in `looks.json`. With none, there is no `"next"`.
- It has **only** the day, the hint and the tease (base64 of the PNG). Never the look's id,
  name, version, size, Ko-fi item or preview: those stay as hidden as its pack, and its pack and
  preview still answer 404 `no such look` / `no such preview` until its day, as a look that does
  not exist. The tease goes out with only the chunks of its picture (`IHDR`, `PLTE`, `tRNS`,
  `IDAT`, `IEND`): a name, a date or a program written into the file does not go along.
- `"tease"` is left out when the file is missing, over 2 KB, larger than 12 × 7 or not a PNG.
- The app shows it as a blurred card, "Coming Friday", with the hint and the days left
  ([docs/stream-scenes.md](../../docs/stream-scenes.md#the-look-of-the-week)). Apps before 0.8.0
  do not know `"next"` and pass it by.
- **Its skin, teased with it:** when a controller skin of `skins.json` is made for that look
  (`"look"`), its file is in the folder and `<skin id>-tease.png` is a tease as above (a PNG of at
  most 12 × 7 and 2 KB, with only the chunks of its picture), `"next"` also has
  `"skin":{"tease":"<base64 of the PNG>"}`, and nothing else of the skin: never its id, name,
  version or Ko-fi item. Of several skins for that look, the first in `skins.json` with a tease.
  Without the file, or with a tease that is missing, too large or no PNG, there is no `"skin"`; a
  skin of a later look is never teased. The app's and the page's **Controller skins** show it as a
  card like the look's ([docs/controller-skins.md](../../docs/controller-skins.md#having-them)).
  `promo/skins/make-skins.cjs` writes the teases next to the skins' files.

```json
"next":{"from":"2026-12-11","hint":"Paper, string and a windy hill.","tease":"iVBORw0KGgo...","skin":{"tease":"iVBORw0KGgo..."}}
```

### Controller skins

The same folder holds the controller skins ([docs/controller-skins.md](../../docs/controller-skins.md)):
`skins.json` and one `<id>.psrptskin` each, as `promo/skins/make-skins.cjs build` writes them, signed
with the project's content key (this file hands them out; the app and the page check them), and for
each skin made for a look its `<id>-tease.png` (see [The next look](#the-next-look)).

```json
{"skins":[{"id":"night-drive","name":"Neon Night","version":1,"family":"look","look":"neon-night","kofi":"...",
           "about":"Gloss black, a neon rim and a sunset on the touchpad."},
          {"id":"walnut","name":"Walnut","version":1,"family":"classic"}]}
```

- **A skin made for a look (`"look"`) comes out with that look and never before:** on the look's day
  in `looks.json`, once its pack is there. A day of its own in `skins.json` counts for nothing. Until
  then nothing of it is handed out: not in the list, not its file, not named to a code that covers it
  (redeem), not choosable with credits. A look `looks.json` does not list keeps its skin hidden.
- Any other skin comes out on its `"from"`, or at once without one.
- `"about"` (optional): one line about the skin, at most 240 characters, which the project's website
  shows with it (the first paragraph of its Ko-fi item's text). Like everything else of a skin, it is
  handed out only from the skin's day on.
- `GET ?v=1` lists the released ones as `"skins"` (id, name, version, family, look, set, size, kofi, about), and
  `GET ?v=1&skin=<id>` hands out a released skin's file to anybody: it travels to everybody in a
  session anyway, and the app's picker draws skins from it before they are bought.
- **Matching skins come in sets** (`"set"` on each skin, `"sets"` next to `"skins"`):

  ```json
  {"skins":[{"id":"golden-hour","name":"Golden Hour","version":1,"family":"matching","set":"perfect-fit"},
            {"id":"blue-hour","name":"Blue Hour","version":1,"family":"matching","set":"perfect-fit"}],
   "sets":[{"id":"perfect-fit","name":"Perfect Fit","of":2,"kofi":"...","about":"Two skies cut as one jigsaw."}]}
  ```

  `"of"` (2 or 4) is how many friends the set's item on Ko-fi is for: it gives a code for each, every
  code holding every skin of the set, so each friend picks one. A set's skins come out together, once
  every one of them is out and there are exactly `"of"` of them; until then none of them is listed or
  handed out. A skin naming a set `"sets"` does not have, or a look's skin naming one, is no set's.
  `GET ?v=1` lists the sets that are out as `"sets"` (id, name, of, kofi, about), none before. Credits
  (skins to choose) never choose a set's skin: `choose` answers 403 `set`.
- **An earned skin** (Kindred, of Bring your friends' set): `"earned": true` in `skins.json` and no `"kofi"`
  (one there is dropped); `GET ?v=1` lists it with `"earned": true`, and credits never choose it
  (`choose`: 403 `earned`). It comes with the reward code of the set, not from the shop.

### Emote packs

The emotes of a session (an emote at a player's name and over everybody's picture,
web/js/emotemotion.js, docs/emotes.md) come eight to a pack. The free pack is in the apps; each premium
pack's pictures and sounds are one signed file, `<id>.psrptemote`, which this server hands out.
`emotes.json` in the looks folder lists the packs that can be bought (never `free`, which is everybody's):

```json
{"emotes":[{"id":"neon","name":"Neon Nights","version":1,"kofi":"..."},
           {"id":"pixel","name":"Pixel Party","version":1,"kofi":"...","from":"2027-01-08"}, ...]}
```

- Both are made by `node promo/emotes/make-packs.cjs build --key ~/PSRemotePlayTogether-skins.key` (the
  skins' content key; private, like the skins' sources): copy `build/emotes/*.psrptemote` and
  `emotes.json` into the looks folder. A pack with a `from` day comes on that day, as a look does; a new
  `version` makes the apps fetch its file again.
- `GET ?v=1` lists the released ones as `"emotes"` (id, name, kofi, version, and `size` once the file is
  there), for the apps' "Get it" and their files; `GET ?v=1&emote=<id>` is a released pack's file, to
  anybody: everybody in a session draws everybody's emotes. The apps check its signature
  (coplay/emotepack.h: `"PSEM"`, the format, Ed25519 over the rest, then the JSON as qCompress writes it)
  and keep it.
- A code holds packs as `"emotes":["neon"]` (`php psrpt_looks.php issue <order> emote:neon`, or the shop's
  webhook with `psrpt_looks_code_create(..., $emotes)`, by the item's `kofi` code); redeem, peek and
  purchases say them as `"emotes"`, and a code of packs alone works. Each pack owned is an ownership proof
  `emote:<id>` (below).
- A supporter has every pack: the host takes that from the supporter's proof, so there is no `emote:`
  proof for packs a code does not hold.

### Entrances

How a player arrives over the game picture when they come into a session (docs/entrances.md). Pop in
(`hello`) is in the apps and everybody's; each other entrance's drawings and sound are one signed file,
`<id>.psrptentrance`, which this server hands out. `entrances.json` in the looks folder lists them (never
`hello`):

```json
{"entrances":[{"id":"royal","name":"Royal","version":1,"kofi":"..."},
              {"id":"coffee-house","name":"Coffee House","version":1,"look":"coffee-house"},
              {"id":"kindred","name":"Kindred","version":1,"earned":true}, ...]}
```

- The files are made by `promo/entrances/make-entrances.cjs` with the skins' content key (private, like the
  skins' sources): copy them and `entrances.json` into the looks folder. One with a `from` day comes on that
  day; a look's own (`"look"`) comes with its look and never before it; a new `version` makes the apps fetch
  its file again.
- `GET ?v=1` lists the released ones as `"entrances"` (id, name, kofi, version, `look` for a look's own,
  `earned` for Kindred, and `size` once the file is there), for the apps' choice and their files;
  `GET ?v=1&entrance=<id>` is a released entrance's file, to anybody: everybody in a session sees whoever
  arrives in it. The apps check its signature (coplay/emotepack.h: `"PSEN"`, the format, Ed25519 over the
  rest, then the JSON as qCompress writes it) and keep it.
- A code holds entrances as `"entrances":["royal"]` (`php psrpt_looks.php issue <order> entrance:royal`, a
  look's full set, or the Kindred set); redeem, peek and purchases say them as `"entrances"`. Each entrance
  owned is an ownership proof `entrance:<id>` (below), which a guest's Hello carries, signed for it, as a
  nameplate's.
- A supporter has every one but Kindred: the host takes that from the supporter's proof, so there is no
  `entrance:` proof for entrances a code does not hold. Kindred is never sold; Bring your friends gives it,
  and it shows only with its proof, a supporter's too.

## The codes folder

`PSRPT_LOOKS_CODES_DIR` (unless set, `codes` in the looks folder) holds the codes. Unlike the packs
they cannot be made again: **keep this folder and back it up.** A lost code file is a buyer whose
looks no longer install on a new computer.

| File | What |
|---|---|
| `<sha256 of the code>.json` | `{"v":1,"looks":["neon-night"],"skins":["night-drive"],"skin_credits":0,"order":"<sha256 of the order id>","created":<Unix time>,"owners":["<sha256 of an owner token>", ...],"mail":"<mail mark>","seen":{"<sha256 of an owner token>":<Unix time>}}`; one of a set's codes has `"set":"<its id>"` and every skin of the set |
| `owners/<sha256 of an owner token>.json` | `{"codes":["<sha256 of a code>", ...]}`: the codes that installation redeemed |
| `limits/<YYYY-MM-DD>/<sha256>` | the day's count of something limited, such as new codes for one address or numbers for one code; of level packs a count for each level: `{"moon":2}` |
| `members/<name>.json` | a membership (below); `<name>` is a keyed hash of the buyer's e-mail address |
| `pool.txt` | the supporter keys signed ahead (`PSRPT_SUPPORTER_POOL`) |
| `pool-used.txt` | every pool id ever given to a membership, one per line: an id is never given twice |

A code with a membership has `"member":"<name>"` too. While a move waits for its number, a code has
`"move":{"owner":"<sha256 of the token>","number":"<hash of the number>","until":<Unix time>,"tries":<n>}`.
One of a batch, many codes an operator made at once to be handed out, has `"batch":"<32 hex digits>"` and
`"no":<its number>`, `"redeemed":<Unix time>` once somebody redeemed it, and where the batch has a last day,
`"redeem_by":"<YYYY-MM-DD>"`: nobody can redeem it for the first time after that day (it ends when it is over
everywhere, 12 hours after it is in UTC), and whoever redeemed it in time adds computers later as with any code.
A code that a new one replaced (lost) keeps only `{"v":1,"replaced":<Unix time>}`: redeeming it
answers that it was replaced.

A code is 16 of 32 letters and digits (no 0, 1, I or O), `XXXX-XXXX-XXXX-XXXX`: 80 bits from the
system's random source. Guessing one is no way in, and the edge's limit per address stands in front
of anybody who tries; the file reads no addresses itself.

For whoever runs it, on the server's command line (it reads the same settings). Run it as the
web server's user, so that the server can still write the code's file when it is redeemed (on
gamernova.net's Docker servers: `docker compose exec -u www-data web bash -c "cd /var/www/html && php api/psrpt_looks.php …"`):

```bash
php psrpt_looks.php issue <order> <look id> [<look id> ...]   # a new code for these looks, printed
php psrpt_looks.php find <o-... | order>                      # the codes behind a stamp or an order
php psrpt_looks.php mail <order | code> <e-mail address>      # the address's mark on the codes of an order, or one code
php psrpt_looks.php pool                                      # ids left in the pool, and how far its keys reach
php psrpt_looks.php member <supporter id>                     # the membership that has this id
php psrpt_looks.php revoke <supporter id>                     # ends it and withdraws its ids
```

- **A buyer's e-mail got lost:** they ask for a new code in the app (**Lost your code?**), when
  their code has the mark. For an order from before the marks: `mail` with the Ko-fi transaction id
  of the order (or the code) and the address it was paid with, once; from then on lost and move work
  for it. Or `issue` with the transaction id and the looks, and send them the code: its packs name
  the same order as the first code's.
- **A pack turned up in public:** `find` with its `licensee` (`o-…`) shows the code's file; the
  order is the one whose transaction id `find` also leads to. **Deleting the code's file withdraws
  it**: none of its installations gets that look again.
- **A supporter key turned up in public, or a payment was taken back:** `revoke` with its id ends
  the membership and writes its ids into the file of withdrawn keys (`PSRPT_SUPPORTER_REVOKED`),
  which every server of the project reads.

## Getting a purchase back

The e-mail address of the Ko-fi order proves a purchase. The file never stores it: each code carries
its **mail mark**, `hash_hmac('sha256', 'psrpt-kofi-email:' . mb_strtolower(trim($address)), $key)`
(`psrpt_looks_mail_mark()`), the same formula and key as the shop's webhook uses for its own marks
(`psrpt_kofi_fingerprint()` on gamernova.net). The webhook passes the mark to
`psrpt_looks_code_create()`; a typed address is turned into its mark the same way and compared.

It needs two settings, both only in `psrpt_looks.config.php` (or the key as an environment
variable): **`PSRPT_LOOKS_MAIL_KEY`**, the key (the website's `PSRPT_KOFI_FINGERPRINT_KEY`), and
**`PSRPT_LOOKS_MAILER`**, a function `fn(string $to, string $subject, string $text): bool` that
sends a plain-text e-mail (UTF-8) and says whether it went out. With a fourth parameter,
`string $html`, it gets the same e-mail as HTML too, in the project's own layout (the shop's code
e-mails' dark card, the app's icon and name, the number or code large in a box), and sends both as
`multipart/alternative`; a mailer with three parameters keeps sending the text alone. A fifth one,
`string $as`, is the sender's name: `ControlTogether`, or `VacuumAdventure` for the new codes that
hold that game's levels and nothing else, an e-mail in the game's own look that names TikNova, where
they are redeemed. Without both, `lost`, `move` and
`move_confirm` answer 501 `"code":"unavailable"` and nothing else changes; redeeming then says that a
full code cannot be moved.

- **A lost code** (`lost`, the address): every code with that address's mark gets a new code in its
  place: the same looks, order and membership, the same installations (their lists point at the
  new code) and when it saw them. They go to the address in one e-mail; codes that hold levels of
  VacuumAdventure and nothing else go in one of the game's own beside it. Only once an e-mail went
  out do the old codes of the codes in it stop working; if the mailer fails, nothing changes for them.
- **A code in use on all its computers** (`move`, the code, the installation's token and the
  address): when the address is the code's, a number of 6 digits (`random_int`) goes to it; the
  code keeps only a hash of it with the installation, for an hour. `move_confirm` with the number
  puts the installation in the place of the one the code **saw longest ago** (each code notes, at
  most once a day, when an installation redeemed, fetched a pack or renewed its key; one it never
  saw since this came counts as oldest). That one leaves the code's list and a membership's place,
  and keeps what it installed, without updates. Five wrong numbers make the number void; a new
  number replaces the one before. No link to click: mail scanners open links by themselves.
- **A computer being sold or reset** (`release`, the token): it gives up its places on every code it
  redeemed, and a membership's place. It needs no mail and works without the two settings.
- **Membership codes** move like any other: the place the computer used longest ago had in the
  membership goes to the new one, which gets the membership's key at once. The old one keeps its
  key until that runs out, but gets no new one.
- **Nobody learns which addresses bought:** `lost`, `move` and `link` answer the same `{"v":1,"ok":true}`
  whatever they find, and they answer before they look (the answer goes out whole, with its
  length, and the work goes on after it), so that the time it takes says nothing either. This needs
  PHP-FPM, or a proxy in front that goes by the answer's length: with PHP as a module of the web
  server and nothing in front, the connection closes only when the work is done, e-mail included.
  `move_confirm` and `link_confirm` say the same as well: where no number was sent (another address,
  or the day's limit), one that nobody can type is waited for in its place, with the same hour and the
  same five tries, and it replaces a number sent before just as a new one does. Of an address that
  bought nothing, nothing is kept.
- **Limits:** `PSRPT_LOOKS_LOST_PER_DAY` (3) new codes per address and day; `PSRPT_LOOKS_MOVES_PER_DAY`
  (3) numbers per code and day, so a wrong number is a guess among a million, at most 15 a day.
  Beyond them the same answer, and no e-mail. `lost` reads every code's file once per request (a
  quick text search first): fine for some thousands of codes.
- **Orders from before the marks** get theirs with `mail` (above).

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
- **Installations:** one place takes up to `PSRPT_LOOKS_OWNERS_PER_CODE` (6) installations; a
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

**One bought as a thing of its own** (a tier for 1, 3, 6 or 12 months, for oneself or as a gift) is made by
`psrpt_looks_member_gift()`: never the buyer's own membership, so a supporter can give one away, and always with a code
of its own. It has `"wait": <days>` and no paid time yet: its days begin when the code is redeemed for the first time,
after the ones that installation has from another membership, so nothing is lost. It takes ids of the pool only then; with
too few of them it goes on waiting. Nobody redeems it: forgotten after four years. `peek` and the linked purchases say
`"member": "<tier>"`, `"member_days"` (what it was bought for) and `"member_waits": true` until it began.

What the shop offers of them is in `memberships.json` beside `looks.json`, read into the list's `memberships`:
`{"memberships":[{"tier":"streamer","kofi":"<code>","lengths":[{"months":3,"price":"27 €"}]}]}` (`tier`: `supporter`,
`streamer` or `venue`; the months are the Ko-fi item's variations; one without an item or a length is not offered).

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
| `PSRPT_LOOKS_OWNERS_PER_CODE` | 6 | Installations one code works on (one place of a membership); ControlTogether and CryptoPad take one each (3 until 2026-12) |
| `PSRPT_SUPPORTER_POOL` | `pool.txt` in the codes folder | The supporter keys signed ahead |
| `PSRPT_LOOKS_MAIL_KEY` | (none) | The key of the mail marks: the shop's webhook's (secret); without it no lost and no move |
| `PSRPT_LOOKS_MAILER` | (none) | Only in `psrpt_looks.config.php`: `fn(string $to, string $subject, string $text, string $html, string $as): bool`, sends the e-mail as text and HTML from the sender's name `$as` (with four parameters, without the name; with three, text only) |
| `PSRPT_LOOKS_LOST_PER_DAY` | 3 | New codes one e-mail address may ask for per day (UTC) |
| `PSRPT_LOOKS_MOVES_PER_DAY` | 3 | Numbers for moving one code per day (UTC) |
| `PSRPT_LOOKS_TEASE_BYTES` | 2048 | Only as the constant: the most a next look's tease may weigh |
| `PSRPT_LOOKS_CHOOSE_PER_DAY` | 100 | Skins one code, or levels of VacuumAdventure one installation, may choose with the credits per day (UTC) |
| `PSRPT_LOOKS_SAME_LEVEL_PER_DAY` | 12 | How often one installation or supporter key may fetch the pack of one and the same level of VacuumAdventure per day (UTC); every level is counted for itself, so all of them come on one day, however many there are |
| `PSRPT_LOOKS_PROOF_KEY` | (none) | The file with the secret proof key ("Ownership proofs" below), made with `php psrpt_looks.php proofkey <file>`; without it no proofs are given out |
| `PSRPT_LOOKS_ORIGINS` | (none) | The page for web browsers, comma-separated origins (`https://play.controltogether.com, https://play.gamernova.net, https://crypto90.github.io`): it may ask for the list, a skin, redeem, peek, choose and renew; everything else stays the app's |
| `PSRPT_LOOKS_CLIENT_HEADER` | (none) | The header a proxy in front names the caller's address in (`X-Forwarded-For`); only Bring your friends' networks use it, as a keyed hash of a /24 or /48 |
| `PSRPT_LOOKS_CORS` | (none) | `Access-Control-Allow-Origin` for those pages: `origin` sends the asking page's origin back, or a fixed value; leave it empty when a reverse proxy adds the header (two of them and browsers refuse the answer) |

Another file of the project's own can use its functions without answering a request: it defines
`PSRPT_LOOKS_LIBRARY` and includes the file. The shop's webhook does that to make its codes
(`psrpt_looks_code_create($codes, $looks, $order, $member, $mail, $skins, $skin_credits)`, `$mail` being the
mail mark of the order's address, `$skins` skin ids and `$skin_credits` skins the buyer still chooses;
for a set of matching skins `psrpt_looks_set_codes_create($codes, $dir, $set, $order, $mail)`, which gives
its codes, one for each friend, to be mailed together: one for the buyer, the others to give; its words
for the e-mail are `psrpt_looks_code_words()`'s), to find the looks of an order (`psrpt_looks_list()`), to pay memberships
(`psrpt_looks_member_pay()`) and to see the pool (`psrpt_looks_pool_state()`).

## Ownership proofs

Since 0.9.8 the server tells, signed, what an installation of the app owns, so that hosts in a session
show a guest's skin only with proof that it was bought (docs/controller-skins.md, "Ownership"), and so
that a skin or look added to an app's settings by hand stops counting. CryptoPad reads the same proofs.

- **The proof key** signs proofs and nothing else: no supporter key, no skin file (those stay signed
  offline by the project). Make it once, on the server, as the user who runs PHP:

      php psrpt_looks.php proofkey /path/outside/the/web/root/proof.key

  It writes the secret key into the file (readable only by that user, never printed) and prints the
  public key. Set `PSRPT_LOOKS_PROOF_KEY` to the file, and build the apps with the public key
  (`PSRPT_PROOF_PUBKEY` in CMakeLists.txt, and CryptoPad's). It refuses to overwrite a key: a new one
  makes every proof given out so far worthless. Back the file up with the codes folder.
- **A proof** is `psrpt-o1.<payload>.<signature>`, base64url, the payload
  `{"v":1,"inst":"<installation key>","item":"skin:<id>"|"look:<id>"|"emote:<id>"|"plate:<id>"|"entrance:<id>","iat":<now>,"exp":<now + 365 days>}`
  signed with Ed25519 (coplay/include/coplay/ownership.h reads it). One for each released skin, each
  look, each emote pack, each nameplate and each entrance of the installation's live codes; none for a
  membership (its supporter key is its proof). A guest sends a pack's proof with each emote of it, signed
  for the session (coplay EmoteChallenge), and the host passes the emote on only with it. A nameplate's
  and an entrance's proof go in the guest's Hello, signed for it (coplay WearChallenge).
- **A supporter's proof** (`"item":"supporter:project"`, until the key runs out): `action=proof` with
  the supporter key in `key` adds it when the key is valid now (signed, not withdrawn, not run out);
  otherwise it adds none and the answer says why in `"supporter"`. A guest's Hello carries it instead
  of the key, for the heart next to its name (docs/supporters.md, "The heart"): the key opens the
  relay, the room links and the looks, so it goes to this server only. It names no id of the key's,
  and nothing of the key is kept. The page for web browsers may ask for it too (`PSRPT_LOOKS_ORIGINS`).
- **The installation key** is the app's own Ed25519 public key (`inst`, base64url of 32 bytes), sent
  with redeem, choose, move_confirm and proof. The first one an owner token sends stays its own
  (`owners/<owner>.inst`): a token passed on cannot get proofs for other installations.
- Every answer to redeem, choose and move_confirm has `"proofs"` (every proof of the installation,
  `[]` without a proof key or an installation key), and `action=proof owner=<token> inst=<key>` gives
  them fresh: the app asks a moment after it starts and every 6 hours (at most
  `PSRPT_LOOKS_PROOFS_PER_DAY`, 50, a day).

## Nameplates

Every nameplate is in `plates.json` (the project's own of `PSRPT_LOOKS_PLATES`, the apps'
`coplay/include/coplay/nameplates.h`, every look's own and Kindred's): its numbers (the ring's colours, its
light, the name's colours, `"style":"squares"` for a ring of little squares) and `"art"`, the version of its
decoration's pictures. The list (`?v=1`, `"plates"`) gives what is out: a look's own once its look is out, any
other on its `"from"` (none: at once); one of the project's own with a look's id (Ember's, Sweetheart's) is
listed with that `"look"` from the look's day on, so the apps' shop has it with the look; `"art"` only where
`<id>.psrptplate` is in the looks folder.

The pictures are two files a nameplate, made with the project's private renderer and signed with the
content key (coplay/nameplateart.h, docs/controller-skins.md "Nameplates"): `<id>.psrptplate` (a still and a
small sheet of the decoration moving) and `<id>.large.psrptplate` (a large sheet), handed to anybody with
`?v=1&plate=<id>&part=base|large` once the nameplate is out (everybody draws everybody's); this file does not
check them. Put new ones in place before raising `"art"` in plates.json.

A code's `"plates"` are of these. Redeemed, the answer names them (`"plates"`) and the proofs prove each
(`plate:<id>`). By hand: `php psrpt_looks.php issue <order> plate:aurora plate:imp`. Kindred is never sold;
Bring your friends gives it.

**A look's full set** (promo/looks/RULES.md "Full set": the look, its skin, nameplate, emote pack and entrance)
is sold as a variation of the look's Ko-fi item. The shop finds the pieces by the look's id with
`psrpt_looks_look_pieces()`: the nameplate of `plates.json` with that `"look"` (else the built-in one of the
look's id, Ember's and Sweetheart's), the pack of `emotes.json` and the entrance of `entrances.json`
(`{"entrances":[{"id","look",...}]}`) with that `"look"`; an earned one never. `psrpt_looks_code_create()` puts
them in one code (`"plates"`, `"emotes"`, `"entrances"`).

## Bring your friends

One who brings three friends new to ControlTogether gets the Kindred set, one piece of every premium kind
(`PSRPT_LOOKS_KINDRED`: the skin, nameplate, emotes, entrance and look "kindred"), as one code already
linked to them (docs/friends.md "Bring your friends").

- `action=invite owner=<token>`: one's invite code `r` (10 letters, made the first time), how many new
  friends have vouched (`friends`, at most 3), and `rewarded` with the set's `code` once it is one's. The
  app puts `r` on its friend card, sealed as the rest of the card.
- `action=vouch r=<code> inst=<installation key> sig=<signature>`: a new friend's installation, after 20
  minutes played with the one whose card carried `r`, signs `psrpt-vouch1 <r>` with its key. Each
  installation once in its life (`vouched/<hash>`), never the inviter's own (`owners/<owner>.inst`), at
  most `PSRPT_LOOKS_VOUCHES_PER_DAY` (10) from one network a day.
- **An earned look** (Kindred): its line in `looks.json` has `"earned": true`. It is listed as earned, without a
  Ko-fi item; `action=get` never hands it out for a supporter key (403 `earned`), only to an installation whose
  code covers it (the set's code). The apps show "Bring 3 friends" in place of a price, leave it out of the
  weekly notice and of a supporter's automatic installs. Its line goes in only once this version is live.
- The set comes with the third vouch once they came from at least two networks and on at least two days
  (UTC). Kept until then: a keyed hash of each one's network (salt in `invites/salt`) and its day, the hash for
  at most 30 days (`PSRPT_LOOKS_VOUCH_NETWORK_DAYS`; a vouch older than that keeps counting as one network, and a
  sweep on the day's first invite or vouch request forgets them in every invite); after the set is given, only how
  many they were. The server never learns who the friends are or who brought whom beyond the code.

### Levels of VacuumAdventure (TikNova)

TikNova (github.com/Crypto90/TikNova) has a 3D game, VacuumAdventure, whose first two levels are free. The others are bought in
the same Ko-fi shop, or open with the same membership, and this server hands them out: one level of the buyer's choice, five
or fifteen of their choice, or all of them for good. ControlTogether shows nothing of them.

The looks folder holds them as

```
levels/offers.json          what the shop's items hold: {"offers":[{"kofi":"<item code>","levels":1},
                            {"kofi":"<item code>","levels":5},{"kofi":"<item code>","levels":15},{"kofi":"<item code>","all":true}]}
levels/<engine>/levels.json the signed list of the packs for one version of the game: {"list":"<text>","sig":"<Ed25519>"}
levels/<engine>/<id>.zip    a pack
```

- All of them are made by TikNova's `scripts/home_levels.py pack <folder> --key <its private key>`: copy them as they are, the
  packs first, then `offers.json`, and `levels.json` last. A level that is packed anew reaches everybody who has it within a day.
  `home_levels.py shop <folder>` signs only prices and items anew; the list carries them to the app. An item that is no longer
  sold stays in `offers.json`, so that a late order still gets its levels. The app only unpacks what the signed list names. This file checks
  no signature. The folder must not be reachable from the web, as the looks folder itself.
- A code holds levels as `"levels":["japan"]` (`"all"`: every level, those of later too) and levels its buyer still chooses as
  `"level_credits":5` (`php psrpt_looks.php issue <order> level:japan`, `level:all`, `levels:5`). redeem, peek and purchases
  say both, only for a code that has any, and a code of levels alone works. Each level is an ownership proof `level:<id>`.
- A supporter key opens every level while it runs. What was bought stays when a membership ends.
- The operator's numbers say nothing of who: `counts/levels/<YYYY-MM>.json` has for each day (UTC) how often the list was
  asked for, how many installations with a code asked what they have, how many of them have a membership that runs, and how often
  each pack was fetched, bought or as a member. They are kept for two years (`psrpt_looks_level_counts()`). A code's record says
  where it came from (`"from"`: `kofi`, or `hand` for one the operator made) and which of its levels were chosen (`"chosen"`).
- **The shop's webhook** makes the code of an order with one more question for each of its items:

  ```php
  $offer = psrpt_looks_level_offer($looks_dir, $item_code);          // [levels, levels to choose], or null
  if ($offer !== null) {
      $code = psrpt_looks_code_create($codes, [], $order, '', $mail_mark, [], 0, [], [], [], $offer[0], $offer[1], 'kofi');
  }
  ```

## Protocol

```
GET  ?v=1                  {"v":1,"ok":true,"looks":[{"id","name","version","size","from","preview","kofi"}],
                            "next":{"from","hint","tease","skin":{"tease"}}} ("next", "tease" and "skin" only when there is one)
GET  ?v=1&preview=<id>     image/jpeg
GET  ?v=1&emote=<id>       an emote pack's file (application/octet-stream), see Emote packs
GET  ?v=1&entrance=<id>    an entrance's file (application/octet-stream), see Entrances
POST v=1 action=proof owner=<token> inst=<installation key>
                           {"ok":true,"proofs":["psrpt-o1.…"]}; 503 no_proofs (no proof key), 403 other_installation
GET  ?v=1&levels=<engine>  {"v":1,"ok":true,"levels":{"list","sig"}}, see Levels of VacuumAdventure; 404 for none
POST v=1 action=levels owner=<token> inst=<installation key>
                           {"ok":true,"levels":["japan"],"level_credits":4,"member":false,"proofs":[...]}: of all its codes
POST v=1 action=choose_level owner=<token> inst=<installation key> level=<id>
                           as levels; 409 covered, 403 none, 404 for no such level
POST v=1 action=level id=<id> engine=<n> owner=<token>     (or key=<supporter key>)
                           a level's pack (application/octet-stream), or 403
POST v=1 action=get id=<id> key=<supporter key>
POST v=1 action=get id=<id> owner=<owner token>
                           the pack (application/octet-stream), or {"v":1,"ok":false,"error":"..."}
POST v=1 action=redeem code=<code> owner=<owner token>
                           {"v":1,"ok":true,"looks":["neon-night", ...]}, or {"v":1,"ok":false,"error":"..."};
                           a code with a membership adds "member" ("active", "ended", "waiting" or "full"),
                           and while it is active "key" and "until" (paid until, Unix seconds);
                           403 {"code":"full","move":<bool: movable here>} when its places are taken,
                           410 {"code":"replaced"} for a code a new one replaced,
                           410 {"code":"late"} for one of a batch nobody redeemed by its last day
POST v=1 action=link owner=<owner token> email=<address> [gift=<code>]
                           {"v":1,"ok":true} always; a number of 6 digits to an address that bought (docs/kofi-link.md),
                           or to any address when this installation has a gift to keep (opened, or the gift code)
POST v=1 action=link_confirm owner=<owner token> number=<6 digits>
                           as purchases, the installation now linked; 403 wrong/tries, 410 expired, 404 none
POST v=1 action=purchases owner=<owner token>
                           {"v":1,"ok":true,"purchases":[{"ref","looks","skins","skin_credits","set","member","used","most",
                           "here","given","at"}]}, never a code ("set" for one of a set's codes, "gift" for a gift the
                           address keeps); 404 not_linked
POST v=1 action=keep owner=<owner token> code=<code>
                           {"v":1,"ok":true,"kept":<bool>}: a gift (or a code this installation opened) kept with the
                           linked address (docs/kofi-link.md "Gifts kept"); 404 not_linked
POST v=1 action=use owner=<owner token> ref=<ref>
                           as redeem, for a linked purchase
POST v=1 action=give owner=<owner token> ref=<ref> [again=1]
                           {"v":1,"ok":true,"code","ref"}: a new code for a purchase nobody uses (the old one stops
                           working); 409 used, 409 given
POST v=1 action=unlink owner=<owner token>
                           {"v":1,"ok":true}; release unlinks too
POST v=1 action=gift code=<code>
                           {"v":1,"ok":true} always: a code nobody uses yet marked as a gift as it goes to a friend,
                           so that the friend may keep it with their own address (docs/kofi-link.md "Gifts kept")
POST v=1 action=peek code=<code>
                           {"v":1,"ok":true,"looks":[...],"skins":[...],"skin_credits":<n>,"emotes":[...],
                           "plates":[...],"entrances":[...],"used":<installations>,"most":<places>} and "member"
                           (its tier) for a membership, "set" for one of a set's codes (once its skins are out):
                           what the code holds,
                           redeeming nothing and writing nothing (a gift: the giver's app checks the code
                           before it goes to a friend, docs/friends-protocol.md "Gifts"); 400, 404, 410 as redeem
POST v=1 action=renew owner=<owner token>
                           {"v":1,"ok":true,"member":"active","key":"psrpt-s1...","until":<Unix seconds>},
                           "member":"ended" or "waiting", or 404 when no membership was redeemed there
POST v=1 action=lost email=<address>
                           {"v":1,"ok":true} always (400 for something that is no address)
POST v=1 action=move code=<code> owner=<owner token> email=<address>
                           {"v":1,"ok":true} always (400 for a malformed code, token or address)
POST v=1 action=move_confirm code=<code> owner=<owner token> number=<6 digits>
                           as redeem when it moved; or 403 {"code":"wrong","left":<tries>},
                           403 {"code":"tries"} (the fifth wrong one: void), 410 {"code":"expired"},
                           404 {"code":"none"} (no number for this installation), 400 for no 6 digits
                           (lost, move, move_confirm: 501 {"code":"unavailable"} without the mail settings)
POST v=1 action=release owner=<owner token>
                           {"v":1,"ok":true,"released":<codes it was on>}
```

The app asks with `renew` at its start and once a day while its key from a code runs out within 10
days, and stores the key it gets as its supporter key. A key typed in by hand is never renewed.

An owner token is 32 random bytes in base64url without padding (43 characters).

`choose` (`code`, `owner`, `skin`) spends one of a code's skin credits (a pack of skins of the buyer's
choice) on a released skin the code does not cover yet: for good, under the code's lock, and for
every installation of the code; it answers as `redeem`. 403 `none` without credits, 403 `set` for a
matching skin (it comes only with its set), 409 `covered`,
404 for a skin that is not out, 429 after `PSRPT_LOOKS_CHOOSE_PER_DAY`. `redeem` answers `"skins"`
(the released skins the code covers) and `"skin_credits"` next to `"looks"`, and `"set"` for one of a
set's codes. The operator makes a set's codes by hand with `php psrpt_looks.php issue <order> set:<id>`.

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
- getting a purchase back: the mail mark stored with a code (the webhook's formula, never the
  address); 501 for lost and move without a mailer, while release works; lost replacing every code
  of an address in one e-mail, the old ones refused, the installations and their lists carried over,
  nothing changed when the mail fails; the same answer for an address that bought nothing; three a
  day per address; move with a right, a wrong and an expired number, on another installation, and
  void after five wrong ones; the place of the installation seen longest ago (or never); seen noted
  once a day on a pack's fetch; the limit of numbers; release of every place; `mail` by order and by
  code; a membership's code moved with its place; no address in the codes folder;
- memberships: the key of the month that covers the paid time, three installations on one place and
  one each on a venue's four, a renewal's later key, a lower tier, a lapsed membership, an empty and
  a short pool, `pool`, `member` and `revoke`, ids never given twice, and that a membership is
  forgotten 90 days after its paid time;
- that a look before its day stays hidden;
- the next look: the soonest after today with its pack and a hint, never a released one; only its
  day, hint and tease, with no id, name, Ko-fi item, preview or size in the answer, its headers or
  the tease (whose text chunks are dropped); no tease when it is missing, over 2 KB, larger than
  12 × 7, not a PNG or broken; a hint that names the look, runs over 80 characters or a line counts
  as none; no `"next"` without a hint;
- the next look's skin: `"skin"` with its tease alone (its text chunks dropped), no id or name of it
  in the answer, its headers or the tease; none without its file, or when its tease is missing, over
  2 KB, larger than 12 × 7 or not a PNG; never the tease of a later look's skin;
- that no other file of the folder is handed out;
- that web pages are refused.
