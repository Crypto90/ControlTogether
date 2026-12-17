# Controller skins

Since 0.8.1 your controller can look the way you choose, for everybody in your session: on their game
picture, in their stream and in their OBS overlay. A **free colour** (the fourteen of the display, free
for everybody), or a **skin**: one of the project's drawings of a controller. Both are drawn on the
shape of the controller you really hold (PS5, PS4 or Xbox), or on the one you chose for it.

## Choosing

**Settings → Controller skins** (right under Stream scenes). In a web browser, **Controller skins…** on
the join page and in the stream menu has the Controller shape, the free colours and the supporter key;
**skins are chosen in the app only**, and the page leads there (the page still draws everybody's skin
in a session).

- **Controller shape**: **Automatic** (the default) draws the controller you hold: a DualSense as the
  PS5 controller, a DualShock 4 (or 3) as the PS4 one, an Xbox controller as the Xbox one, anything else
  (and the keyboard) as the PS5 one. **PS5**, **PS4** or **Xbox** draws that one, whatever you hold. It
  goes with you into your next session: it is the controller kind your app or page reports in the
  session (`ControllerKind`), so players on 0.8.0 see it too. Nothing else follows the kind: haptics,
  the triggers and the light bar go by the controller you really hold.
- **The stage** (since 0.9.8, as in CryptoPad): at the top, your controller large, in your look on the
  shape everybody sees, moving with the controller you hold. **Demo** makes it play by itself (one
  button at a time, 0.4 s each, the sticks circling, the triggers in turn: CryptoPad's `demo_state`,
  `demoPad()` in both `padshapes.js`, `OverlayServer::DemoPad`), on the stage and, while no session
  runs, in OBS as one player in your look, for setting up a scene without a controller. Not kept: off
  at every start. The page has the stage and Demo too (Demo there for its stage only).
- **Try on** (since 0.9.8, app only): a click on a skin that is not yours shows it on the stage, with
  "Trying on …", "Not yours yet: the others and OBS keep seeing your own look", its Ko-fi buttons (or
  **Choose with your code** with skins to choose) and **Back to mine**; its card says **On the stage**.
  It sends nothing and chooses nothing; a click on its card again, a colour or a skin of yours ends it.
  It draws the file the card already has: every released skin's file is fetched to draw the cards,
  and a skin whose look is not out yet is not listed at all.
- **Your controller**: what everybody sees, a free colour or one of your skins. It goes with you into
  your next session.
- The skins by family: **From our looks** (one in the spirit of each stream look, out on the same day as
  its look), **Earned with friends** (below), **Matching, for friends** (sets: below), **Inspired by
  classics**, **Our own**. Each is drawn from its file, also before you have it.
- **Their controllers on your screen** (Settings → Overlays & OBS, the display's options, and Options… on
  the page): *Their own looks* (the default), or one colour for all, on your screen only. The OBS overlay
  follows each player's look too; `?skin=` in its address still forces one colour (a free colour's name:
  that colour on each one's controller; a PS4 or Xbox colour's name: that one for all).
- The controller the console gets ("Console") is drawn in the host's look, as the console's own
  controller: a DualSense, or a DualShock 4 on a PS4. A game on a computer gets the host's.
- **A free colour for each controller** (since 0.9.8, as in CryptoPad 0.3): **Free colours** has a
  picker for each controller, the one drawn now first: the PS5 controller's fourteen colours, the PS4's
  fifteen (CryptoPad's Black, White, Blue, Red, Dracula, then Gold, Silver, Rose Gold, Midnight Blue, Steel
  Black, Titanium Blue, Electric Purple, Sunset Orange, Green Camouflage, Crystal) and the Xbox's seventeen
  (CryptoPad's Black, White, Blue, Dracula, then Pulse Red, Shock Blue, Electric Volt, Deep Pink, Velocity
  Green, Astral Purple, Stellar Shift, Mineral Camo, Arctic Camo, Elite Series 2, Elite Core White, Red and
  Blue), named as CryptoPad names them (`colourName()`). The ones after CryptoPad's own are drawn by
  `scripts/padcolours/make.py` from CryptoPad's blue PS4 and white Xbox pictures, a part of the drawing at a
  time (the shell, the wells, the d-pad, the rings, the grips), into the app's and the page's folders and,
  with `--cryptopad <its checkout>`, into CryptoPad's; an older app that gets one of them from a player
  draws that controller in the nearest of the player's PS5 colour instead. Until a PS4 or Xbox colour is picked, that controller follows
  your PS5 colour by the nearest of its own (its card says **In use · nearest**, its note "Until you pick
  one, it is the one nearest to your PS5 colour: now …"); **Follow my PS5 colour instead** goes back to
  that. Picking one makes your look a free colour with the PS5 colour chosen last. Kept as
  `skins/colour_ds4`, `skins/colour_xb` (`""`: follow), and on the page `psrpt.skins.colourDs4`/`Xb`.
- **The free colours on the PS4 and the Xbox controller** while they follow: their pictures in the nearest
  colour, by one table (`web/js/padshapes.js`, the app's `gui/src/qml/controls/padshapes.js`, the OBS
  overlay's `overlay.js`; `test/web/padshapes.test.mjs` holds them together): White and Chroma Pearl the
  white ones; 30th Anniversary and Sterling Silver the silver PS4 and the white Xbox controller; Black the
  black ones; Gray Camouflage the Steel Black PS4 and the Mineral Camo Xbox controller; Cobalt Blue the blue
  PS4 and the Shock Blue Xbox controller; Starlight Blue the Crystal PS4 and the blue Xbox controller;
  Chroma Teal the blue ones; Cosmic and Volcanic Red the red PS4 and the Pulse Red Xbox controller; Galactic
  Purple and Chroma Indigo the Electric Purple PS4 and the Astral Purple Xbox controller; Nova Pink the Rose
  Gold PS4 and the Deep Pink Xbox controller (until 0.9.9 the PS4 and Xbox controllers had fewer colours,
  and some of these were drawn black, white or Dracula). Without a colour: the plain controller (the white
  PS5, the black PS4 and Xbox), as the OBS overlay has always drawn it.

## Having them

- **Supporters** (any tier, while the supporter key is valid) have every skin, also the new ones.
- **Bought on Ko-fi**: a skin on its own (3 €, its own item: the skin's card opens it, by the `kofi` code
  the server lists with it), a look together with its skin (5 €: the look's item in its option **With
  its controller skin**; a look's skin card links to it as **with its look 5 €**, and the Look page's
  cards say **With its skin 5 €**), or **Any 4 skins of your choice** (9 €), **skins to choose**: the
  code holds a number of skins, picked one by one, any time, in the app. Each pick asks first: it can't
  be changed, and it is the code's for good, on all its computers.
- Codes are redeemed under **Settings → Supporter → Bought on Ko-fi**, on up to six installations, as for
  the looks: the same code also works in [CryptoPad](https://github.com/Crypto90/CryptoPad), the project's
  controller overlay for OBS, and each app on each computer takes one place; **Lost your code?** and **Remove this computer from my purchases** are there too. The page
  for web browsers redeems none (until 2026-11-27 it could; what it kept of it is cleared).
- A skin made for a look is never out before its look: the server hands nothing of it out (list, file,
  codes, choosing) until the look's day in its `looks.json`.

### Earned with friends

**Kindred** is the controller skin of the Kindred set, what a player earns by bringing friends (three
friends they invited who have played with them): an embroidered badge of midnight twill with a gold edge
and laurels, and on the touchpad four lights (the player and the three friends) linked by threads under a
small heart, in the colours of the set's nameplate. It is **never sold**: no Ko-fi item, no price in the
apps (its card says "Try it on · bring 3 friends"), never chosen with skins to choose (the server answers
`choose` with 403 `earned`), and **not included for supporters**: a supporter has every other skin by
being one, an earned skin only by its proof, as anybody else. The looks server lists it with
`"earned": true`, and its signed file says `"earned": true` too, so that a host wants its proof also from
a guest who is a supporter (`HostConfig::skin_earned`).

### Matching skins

Skins that belong together come in **sets**, for two (5 €) or for four (9 €): **Perfect Fit**, two skies cut
as one jigsaw (Golden Hour and Blue Hour, each with a piece of the other's sky), and **Four of a Kind**,
the four aces of a four-colour deck. A set's item on Ko-fi gives **a code for each friend**: two or four
codes in one e-mail, one for the buyer and the others to give, and every code holds every skin of the
set, so each friend picks the one they like and you match in every session.

- **Settings → Controller skins** shows them in **Matching, for friends**, by set: the set as one card two
  cards wide (a pair turned to each other, four fanned out as a hand of cards), **For two** or **For
  four**, and what its item brings ("5 € · a code for you, one to give"), then its skins, each to try on
  ("Try it on · for two"; on the stage **Both · 5 € on Ko-fi** / **All four · 9 € on Ko-fi**). The phone
  and TV apps' Controller skins page (`web/looks.html`) has the same.
- A matching skin comes only with its set: it is not sold on its own, and skins to choose (the "any 4"
  pack's credits) never pick one (the server answers `choose` with 403 `set`). Supporters have them
  included, as every skin; for them the set's item is a way to give it.
- **Giving a code**: Friends → **Give a gift…** lists the sets under **Matching skins, to match with them**
  (gift `match:<set>`, docs/friends-protocol.md "Gifts"); paste one of the codes, and it arrives
  gift-wrapped, with the set on the card ("pick yours, and you match …", **Pick yours**). A code given
  any other way works as well: a code is for whoever redeems it.
- A set comes out once all its skins are out, and its skins only together; the server lists the sets as
  `"sets"` (`id`, `name`, `of`, `kofi`, `about`) and each skin of one with `"set"`, and names a code's
  set in `peek`, `redeem` and `purchases` ([server/looks/README.md](../server/looks/README.md#controller-skins)).
- **Teased with its look.** Ahead of that day, as the next look is teased on the Look page, the app's
  **Controller skins** shows a card for its skin first in **From our looks** (since 0.8.2; at the end before): its
  tease blurred where a skin's controller stands, "Coming Friday", a "?" with the look's hint, and
  **With next week's look** with its day and the days left ("yours" for a supporter). Nothing to
  click, and nothing that names it: the server sends only the tease, a picture of 9 × 7 pixels made
  from the skin on the PS5 controller (`"next"."skin"`, [server/looks/README.md](../server/looks/README.md#the-next-look)),
  no id, name or file before the day.

## How the others see it

Your skin travels in the session like your picture: no server is asked while you play, it works on a
LAN and through the relay, and nobody but the session learns of it.

- A guest's **Hello** carries its look after the supporter key's place (empty from 1.2.3): none, a free colour by its name, or a
  skin as a `BlobRef` (the first 8 bytes of its SHA-256 and its size). Each look on the wire is its kind,
  its length and its bytes, so that a kind of a later version is skipped.
- **A colour for each controller** (since 0.9.8) is kind 3, `LookKind::Colours`: the PS5 colour, the
  PS4's and the Xbox's own, three `Str8` names (`""` for the nearest). It is sent only when a PS4 or Xbox
  colour of its own is picked; otherwise the look goes as kind 1 as before, which every version reads.
  Older versions skip kind 3 and draw that player's plain controller.
- The **host** fetches a guest's skin file in chunks, as it fetches pictures, checks its signature and
  only then tells the others; a file signed by anybody else is thrown away.
- The **session state** carries every player's look after the control state. Guests fetch the skins
  they do not have from the host.
- **Older versions** (0.8.0 and before) stop reading before the looks: they draw everybody in their own
  one colour, as before. Nothing else changes for them, and no protocol version changes.

## Where friends see it

A controller in its look is seen outside sessions too, small and a little tilted, as if put down on the
table: next to a friend's name, in front of a public room's cover, and with the people on the card after
a good session. What says it is the same everywhere (`web/js/friends/pad.js`, the app's `padfield.h`):

    {"kind":"skin","id":"night-drive","shape":"ds"}
    {"kind":"colour","colour":"PS5 (cosmic red)","own":"Xbox (white)","shape":"xb"}

`shape` is the controller shape chosen (Automatic: the PS4's or the Xbox one where only that one has a
colour of its own, else the PS5 one), `own` that shape's own free colour where it has one. Anything else
is none. A skin is drawn from its file, which the looks server gives anybody (`?v=1&skin=<id>`); the app
keeps every released one anyway (Controller skins). The page draws with `padbadge.js`, the app with
`controls/PadBadge.qml` (PlayerPad, as on the game picture). The phone, tablet and TV apps draw their
own screens themselves and ask a web view without a window on `padpicture.html` for a picture of it
(`padpicture.js`), so that there is one drawing of each look.

- **Friends** see it on the friends card's profile, sealed as the name and the picture are
  ([friends.md](friends.md), "Their controller"). A change goes on the card at once, and each friend
  gets a note (`{"t":"card"}`) to fetch it again; older apps fetch it before the next message.
- **A public room** shows its host's ([psrpt_rooms.php](../server/rooms/psrpt_rooms.php), `pad`). A free
  colour goes with any room. A skin goes with a supporter's room (a supporter has them all), or with the
  host's ownership proof of it (`pad_proof`, see Ownership) and this installation's signature
  (`pad_sig`, base64url) of `psrpt-own1 skin in this room`, the room's id and the skin's id: a proof
  that went to a host in a Hello is of no use there without the installation's key. Proof and
  signature go only to the project's own list, which keeps neither; anything that does not hold lists
  the room without a controller.
- **The card after a good session** ([supporters.md](supporters.md)) shows each player's as last seen
  in the session, drawn from the session's own copy of a skin.
- **Get it**: a friend's controller opens bigger with its name. A skin's **Get** leads to Controller
  skins in the apps and to its item on Ko-fi on the page; a free colour's to one's own colours.

## The file

One file per skin, `<id>.psrptskin`, at most 48 KB (it travels like a picture):

```
"PSKN"  1 (format)  Ed25519 signature (64 bytes)  body
```

The **body** is the skin's JSON as Qt's `qCompress()` writes it: its length (4 bytes, big endian), then
the zlib stream; at most 1 MB unpacked. The **signature** is over `"PSKN"`, the format byte and the body,
with the project's content key: a key pair of its own (`PSRPT_SKIN_PUBKEY` in `CMakeLists.txt`,
`SKIN_PUBLIC_KEY` in `web/js/skinrender.js`). A build or page without it draws no skins.

```json
{
  "format": 1, "id": "forged-iron", "name": "Forged Iron", "version": 1, "family": "own", "look": "…",
  "licence": "…", "press": "#ff9a3c", "earned": true,
  "shapes": {
    "ds":  { "vb": [-34, -6, 868, 672], "defs": ["<linearGradient id=\"k0\" …>…</linearGradient>", …],
             "back": "…", "front": "…", "top": "…",
             "press": { "l2": "…", "cross": "…", "home": "…", … },
             "caps": ["…", "…"], "capsOn": ["…", "…"], "sticks": [[290, 388], [510, 388]], "travel": 20 },
    "ds4": { … }, "xb": { … }
  }
}
```

(`"earned": true` only in an earned skin's file, such as Kindred's: a supporter has it only by its proof.)

Per shape (`ds` the PS5 controller, `ds4` the PS4 one, `xb` the Xbox one; any other controller and the
keyboard are drawn on `ds`), the drawing comes in pieces of SVG, every one over the whole view box:

| Piece | What | When it shows |
|---|---|---|
| `back` | what lies behind the shell: the shadow, the triggers and bumpers at rest | always |
| `press.l2`, `press.r2`, `press.l1`, `press.r1` | a trigger or bumper pressed, between back and front | while pressed; the triggers as far as they are pulled (opacity) |
| `front` | the controller at rest | always |
| `press.<name>` | `touchpad`, `share`, `options`, `up`, `down`, `left`, `right`, `cross`, `circle`, `square`, `triangle`, `home` pressed | while pressed |
| `caps`, `capsOn` | the two stick caps at rest, and pressed in (L3, R3) | one of the two, moved by `travel` units at full tilt |
| `top` | what lies over everything | always |

`defs` holds the gradients and patterns the pieces use (`url(#id)`); each picture is an SVG document of
one piece with only the defs it uses. The app (`gui/src/skins.cpp`, QtSvg) and the page and the OBS
overlay (`web/js/skinrender.js`, the overlay through the app) make the same documents to the byte.

**Only a small part of SVG** is allowed, and the app and the page refuse a file with anything else, also
when it is signed: the elements `path`, `rect`, `circle`, `ellipse`, `line`, `polyline`, `polygon`, `g`,
`linearGradient`, `radialGradient`, `stop`, `pattern`; a list of presentation attributes; values of
letters, digits, spaces and `#().,%-`; `url()` only to its own defs. No text, links, images, styles,
scripts, clip paths, masks or filters. A decoration that must stay inside a part is a pattern of the
whole size used as that part's fill.

The skins are the project's own drawings, on its own outlines of the three controller shapes: they use
none of CryptoPad's pictures (the free colours keep those, gui/res/overlay/NOTICE.md). The art in the
files is not part of the open-source licence (its `licence` says so); the format, the renderer and the
code that reads them are.

## Nameplates

A nameplate is a frame round a player's picture and their name in its colours: the project's own
(Aurora, Gold Laurel, Galaxy, Imp, Glitch…), every look's own (its full set, promo/looks/RULES.md) and
Kindred, earned with Bring your friends. Friends see it in their list, everybody in a session at the
player's name, and the evening's cards of [Your game night](supporters.md) show it.

- **What is open source and what is not.** The drawing is: `web/js/nameplates.js` draws a ring in a
  nameplate's colours with its light, the name in its colours (`drawFrame`, `fillName`), and what
  decorates the ring from pictures (`drawArt`), with only what the browser's canvas and the app's QML
  Canvas both draw alike; the app loads the very same file as `gui/src/qml/controls/nameplates.mjs`
  (`Nameplate.qml`, `NameText.qml`), `test/web/nameplates.test.mjs` holds the two together. The
  nameplates themselves are not: which there are, their colours, and the pictures of what decorates
  them come from the looks server, the pictures in files the project signed.
- **The list.** The looks server's list (`plates`, from its `plates.json`) gives each nameplate's id,
  name, the ring's colours, its light, the name's colours, a style (`squares`: a ring of little squares
  instead of a line) and `art`, the version of its decoration's pictures; a look's own only once its
  look is out. The app (`LiveSkins.servedPlates`) and the page (`addPlates`) keep it.
- **The pictures** (`coplay/include/coplay/nameplateart.h`): two files a nameplate, `"PSPL"`, the format
  (1), an Ed25519 signature with the project's content key (the skins' key), then the JSON as Qt's
  qCompress writes it:

  ```json
  {"format": 1, "id": "…", "version": 1, "part": "base", "licence": "…",
   "still": {"webp": "<base64>", "r": 160},
   "sheet": {"webp": "<base64>", "r": 36, "cell": 152, "cols": 10, "frames": 90, "fps": 15, "loop": 6}}
  ```

  `base` holds a still picture (drawn where nothing moves) and a small sheet of the decoration moving;
  `large` (`{"part": "large", "sheet": …}`) a large sheet for the big views. A sheet is one WebP picture
  of `frames` frames of `cell` pixels, `cols` to a row, `fps` a second, looping after `loop` seconds;
  every picture is `ROOM` (4.2) picture radii wide, the decoration centred. At most 3 MB a file. The
  looks server hands them out (`?v=1&plate=<id>&part=base|large`, server/looks/README.md) once the
  nameplate is out.
- **Drawing them.** The page (`web/js/platesart.js`) fetches a nameplate's files the first time it is
  drawn (the large one only when it is drawn big and moving), checks them with the browser's Ed25519 and
  keeps them for the visit; the phone and TV apps fetch and check them natively (`ct_plate_art_check`;
  `Plates.kt`, `Plates.swift`: kept in their data folder `plates/` by version) and hand them, with the
  list where a page asks for it, to every web view that draws nameplates (the display on the game
  picture, Friends, Controller skins and its shop, the game night's cards: `setPlateArtSource`,
  `addCheckedPlateArt`); the app (`gui/src/liveplateart.cpp`) fetches,
  checks and keeps them in its data folder (`plates/`) and decodes them with FFmpeg's WebP decoder
  (Qt's WebP plugin is in none of its builds), for the QML engine through `image://plateart/`. Until
  they are here a frame is its ring alone. The page and the phones' web views use `plateview.js` (a
  canvas over the picture, the name in CSS colours). In lists a frame moves only under the pointer; in a
  session gently, always.
- **Choosing**: in the apps on Settings › Your style (since 1.3.2; Controller skins links there), under
  Nameplate (the desktop's `StylePage.qml`, the phones' `looksapp.js` on `looks.html?part=style`). Like the
  premium skins, not on the page: its Your style dialog says so and leads to the app.
- **Owning**: 2 € each on Ko-fi, every one for supporters. A nameplate bought is an ownership proof
  `plate:<id>` (see Ownership); the app shows its choice only while it owns it (`LiveSkins::OwnPlate`,
  the phones' `ownPlate()` with `ct_plate_owned`).
- **Friends** see it on the friends card's profile as `"plate":"<id>"`, sealed with the rest
  ([friends.md](friends.md), "Their nameplate"), told like the controller.
- **In a session**: what a player wears that everybody sees goes as an item `kind:id` (`protocol.h`,
  `Wear`; nameplates are `plate:<id>`, entrances `entrance:<id>`, docs/entrances.md). A guest's Hello
  carries it after the supporter's proof, each with its proof signed for that Hello (`WearChallenge`); a
  supporter's needs none. The host passes on
  only what it checked (`Host::WearsOf`), one of each kind, and sends everybody's in the session state
  after the desktop byte. Older apps read neither and show plain names.

## Ownership

Until 0.9.8 a skin counted as one's own by a list in the app's settings (`skins/owned`), and hosts
only checked that a skin was the project's: a skin added to that list by hand, or by a changed build,
showed. Since 0.9.8 the looks server signs what each installation owns, and hosts check it:

- **The installation's own key**: an Ed25519 key pair the app makes once and keeps in its settings
  (`ownership/installation`), never shown or sent; its public half goes with every redeem, choose and
  move to the looks server, which binds it to the installation's owner token.
- **Ownership proofs** (`coplay/include/coplay/ownership.h`, made by the server: [server/looks/README.md](../server/looks/README.md#ownership-proofs)):
  one signed proof per skin and look bought, naming the installation's key, valid a year. They come
  with every answer about codes and fresh a moment after the start and every 6 hours
  (`LiveSkins::RefreshProofs`), and are kept (`ownership/proofs`). Checked offline by the public key
  built into the app (`PSRPT_PROOF_PUBKEY`). A supporter's own skins and looks need no proof here;
  in a session the supporter's proof (`supporter:project`, docs/supporters.md "The heart") stands for
  them, never the key.
- **In a session**, a guest showing a skin it bought sends the skin's proof in its Hello, and signs
  that Hello and that skin with its installation key (`OwnershipChallenge`). The host shows the skin
  only from a supporter (the supporter's proof, or the key of an app before 1.2.3) or with such a
  proof (`Host::SkinOwned`): a proof copied into another
  installation, or made up, does not count; nobody learns the key itself.
- **In the app**, a skin or a look of the project's (a stamped pack) counts as one's own by its proof
  (`LiveSkins::OwnsSkin`, `scenepacks::Usable`); looks of one's own (no stamp) always work.
- **Until 2027-03-01** (`supporter::kProofsNeededFrom`) the old way still counts too: hosts show
  skins from apps before 0.9.8 that send no proof, and the settings' lists still count, so that
  nothing disappears before every app has proofs. A build without the proof key behaves as before.
- What it does not stop: a code shared with others shares its proofs too (there are no accounts),
  and a changed host shows its own guests whatever it likes (the host is trusted with what it shows).

## Servers

`server/looks/psrpt_looks.php` lists the released skins (`?v=1`, `"skins"`), hands out a released skin's
file to anybody (`?v=1&skin=<id>`), and keeps what codes hold (`skins`, `skin_credits`, the action
`choose`). The page for web browsers asked for these until 2026-11-27 and asks for none now; the server
still lets its origins ask (`PSRPT_LOOKS_ORIGINS`). See
[server/looks/README.md](../server/looks/README.md#controller-skins).
