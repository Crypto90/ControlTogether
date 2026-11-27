# Controller skins

Since 0.8.1 your controller can look the way you choose, for everybody in your session: on their game
picture, in their stream and in their OBS overlay. A **free colour** (the fourteen of the display, free
for everybody), or a **skin**: one of the project's drawings of a controller, on the shape of the
controller you really hold (PS5, PS4 or Xbox).

## Choosing

**Settings → Controller skins** (right under Stream scenes), or **Controller skins…** on the join page
and in the stream menu of the page for web browsers.

- **Your controller**: what everybody sees, a free colour or one of your skins. It goes with you into
  your next session.
- The skins by family: **From our looks** (one in the spirit of each stream look, out on the same day as
  its look), **Inspired by classics**, **Our own**. Each is drawn from its file, also before you have it.
- **Their controllers on your screen** (Settings → Overlays & OBS, the display's options, and Options… on
  the page): *Their own looks* (the default), or one colour for all, on your screen only. The OBS overlay
  follows each player's look too; `?skin=` in its address still forces one colour.
- The controller the console gets ("Console") is drawn in the host's look.

## Having them

- **Supporters** (any tier, while the supporter key is valid) have every skin, also the new ones.
- **Bought on Ko-fi**: a skin on its own, a look together with its skin, or **skins to choose**: the
  code holds a number of skins, picked one by one, any time, in the app or the browser. Each pick asks
  first: it can't be changed, and it is the code's for good, on all its computers.
- Codes are redeemed under **Settings → Supporter → Bought on Ko-fi** (the page: in its skins window),
  on up to three computers or browsers, as for the looks; **Lost your code?** and **Remove this computer
  from my purchases** are there too.
- A skin made for a look is never out before its look: the server hands nothing of it out (list, file,
  codes, choosing) until the look's day in its `looks.json`.
- **Teased with its look.** Ahead of that day, as the next look is teased on the Look page, the app's
  and the page's **Controller skins** show a card for its skin at the end of **From our looks**: its
  tease blurred where a skin's controller stands, "Coming Monday", a "?" with the look's hint, and
  **With next week's look** with its day and the days left ("yours" for a supporter). Nothing to
  click, and nothing that names it: the server sends only the tease, a picture of 9 × 7 pixels made
  from the skin on the PS5 controller (`"next"."skin"`, [server/looks/README.md](../server/looks/README.md#the-next-look)),
  no id, name or file before the day.

## How the others see it

Your skin travels in the session like your picture: no server is asked while you play, it works on a
LAN and through the relay, and nobody but the session learns of it.

- A guest's **Hello** carries its look after its supporter key: none, a free colour by its name, or a
  skin as a `BlobRef` (the first 8 bytes of its SHA-256 and its size). Each look on the wire is its kind,
  its length and its bytes, so that a kind of a later version is skipped.
- The **host** fetches a guest's skin file in chunks, as it fetches pictures, checks its signature and
  only then tells the others; a file signed by anybody else is thrown away.
- The **session state** carries every player's look after the control state. Guests fetch the skins
  they do not have from the host.
- **Older versions** (0.8.0 and before) stop reading before the looks: they draw everybody in their own
  one colour, as before. Nothing else changes for them, and no protocol version changes.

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
  "licence": "…", "press": "#ff9a3c",
  "shapes": {
    "ds":  { "vb": [-34, -6, 868, 672], "defs": ["<linearGradient id=\"k0\" …>…</linearGradient>", …],
             "back": "…", "front": "…", "top": "…",
             "press": { "l2": "…", "cross": "…", "home": "…", … },
             "caps": ["…", "…"], "capsOn": ["…", "…"], "sticks": [[290, 388], [510, 388]], "travel": 20 },
    "ds4": { … }, "xb": { … }
  }
}
```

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

## Servers

`server/looks/psrpt_looks.php` lists the released skins (`?v=1`, `"skins"`), hands out a released skin's
file to anybody (`?v=1&skin=<id>`), and keeps what codes hold (`skins`, `skin_credits`, the action
`choose`); the page may ask for these from its own origins (`PSRPT_LOOKS_ORIGINS`). See
[server/looks/README.md](../server/looks/README.md#controller-skins).
