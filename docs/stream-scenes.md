# Stream scenes

Full pictures for a live stream at the moments that are not the game, in the look of
the app (designs: the "Stream scenes" canvas). Each exists twice, after the same design:

- in the app's own live stream ([live streaming](live-streaming.md)): picked under
  **Scenes** in the stream menu, the scene takes the place of the game picture. The
  streamer keeps seeing the game, with a note at the top: "Viewers see: Be right back".
- in OBS, as a Browser Source (1920 × 1080) of the app's overlay server, like the
  overlay: `http://localhost:9412/scene/<id>`.

| Scene | id | Shows |
| --- | --- | --- |
| Starting soon | `starting` | countdown, title and line, who is in the room (HOST / LIVE), how to play along, channel |
| Lobby | `lobby` | everybody's webcam (or picture) in a grid, who talks or one person big, muted, voice chat count, the game picture and name, how to play along (see below) |
| Be right back | `brb` | blurred picture of the game, "back in about N min", line, players and game |
| Play with us | `play` | steps to join, the room (live picture, title, game, how it is played and who gets in), free places, QR code |
| Technical difficulties | `difficulties` | console (or host) connection, voice chat, players |
| Thanks for watching | `ending` | the game, the time played together, everybody who played, next stream, channel |

`/scene/current` shows whichever scene is picked in the stream menu, and nothing while
the game is on: one Browser Source for all of them, switched from the app.

## The lobby

The lobby holds up to 16 people with the host (a room through a relay), and 17 without
overlapping, for a room of a 0.8.0 host. It lays them out in one of three ways, chosen on
the screen of whoever looks at it (`Chiaki.scenes.lobbyLayout`, the same layouts in
`qml/scenes/LobbyLayout.js`, `res/overlay/scene.js` and `web/js/lobbylayout.js`, checked
to be the same text by `test/web/lobbylayout.test.mjs`):

- **Grid**: everybody alike, as large as the window lets them be, near 16:10; rows hold
  the same number or one more, each in the middle (16 people: 4 × 4).
- **Who talks**: who talks is big, the others in a strip beside (below, in a window that
  stands upright). It moves on to another one only after a moment, so that two who talk
  at once do not make it jump, and keeps the last one while nobody talks; on one's own
  screen without viewers, oneself is left out.
- **One person**: whom one clicked is big, the others in the strip.

On the app's own screen the lobby takes the mouse (also over a game, while it is up) and
fills the window, never smaller than half its 1920-wide design, so that it reads the same
in a small window: a click or a tap on somebody shows them big, another click or Escape
shows everybody, and the switch in its head chooses the layout. A controller goes through
the people with the D-pad, A shows somebody big, B goes back, L1 / R1 change the layout.
Grid and Who talks are kept (`scenes/lobby_layout`), One person lasts while they are
there. **The stream follows the screen:** what the streamer chooses is what the app's own
live stream and OBS show, so the streamer can put somebody in the picture with a click.
The switch and its line are only on the screen; the stream has the lobby's foot with how
to join instead.

People come and go without the others jumping: the tiles stay with their people (and their
webcams keep running) and move to their new places. Every colour comes from the look
(green, amber, red and LIVE keep their meaning), the heading in the look's face, and text
always sits on a panel or a shade, so that it reads on a look's background picture.

### Just talk

A session without a game (**Just talk** on the Host page) opens on the lobby by itself,
for the host and every guest, in each one's own look, with a note for a moment: "No game
is shared · ⌘O opens the stream menu". **Scenes** in the stream menu is always there in
Just talk, also without a live stream or OBS: Lobby, Starting soon, Be right back, Thanks
for watching and **Plain view** (the "Just talking" screen with the voices, webcams and the
chat). In Just talk the keyboard goes to the lobby too, and the scenes show with the
OpenGL renderer as well, since there is no game picture to draw them over.

The page for web browsers has the same lobby for Just talk, in the app's own look (the
page has no looks); its stream menu has a **Lobby** switch for the plain view.
`?demo=1` fills a scene with made-up players and a public room, to set it up in OBS
without a session.

## What fills them

All from the app (`gui/src/livescenes.cpp`, `Chiaki.scenes`):

- **Players**: names, pictures, webcams, who talks, muted, HOST and LIVE. Whoever asked
  to be left out of streams (see [live streaming](live-streaming.md)) appears as
  "Player N", without picture or webcam, in every scene and in OBS as well. **Thanks for watching** names
  everybody who was there once, by the name streams may show now, and on the host's stream nobody the host
  removed or blocked (the others' apps are not told who that was).
- **The game**: its name as the console reports it, and a picture of it (640 × 360) taken
  from the stream every few seconds while a scene shows it.
- **The room**: title, how it is played, who gets in, browsers, free places (when
  hosting). How to get in depends on the room: a supporter's own room link, while it leads
  to this session, comes first (public room or not, with a QR code to it; in a browser
  when browsers are allowed, otherwise pasted into the app's Join). Without one, a public
  room with browsers allowed shows the page for browsers (and a QR code to it), a public
  room without them the project's website (controltogether.com, with a QR
  code to its download), and a private session "ask in the chat for an invite".
  Scenes never show an address or an invite.
- **Times**: the countdown of Starting soon starts when the scene is picked (and again
  from the stream menu), the break of Be right back likewise; Thanks for watching counts
  from the start of the session, across a console reconnect.
- **Connection**: while the app gets the console back after a lost connection, Technical
  difficulties says so and, with **Technical difficulties by itself** on, the stream shows
  it without being asked. The live stream keeps going with the session that takes the
  lost one's place.

## Settings

**Settings → Stream scenes**: the channel (shown as twitch.tv/…), the next stream, the
minutes of the countdown and of the break, Technical difficulties by itself, the OBS
addresses (with Copy), and every text. Texts take `{game}`, `{host}`, `{me}`,
`{players}` and `{channel}`; a line whose name is not known is left out. They are kept in
`scenes/<key>` of the settings.

### The look's set on a stage

Settings → Stream scenes shows the look in use on a stage above the looks (`LookSetStage.qml`; on
the phones `web/js/setstage.js`), and this week's look's window shows the week's look the same way:
its scene as a screen standing on the stage's floor (drawn live by the app's own scenes for the look
in use, the six scenes in turn or the one picked under it; for a look not installed, the server's
picture of it), its controller skin standing beside it and playing by itself, you as everybody sees
you with it (your picture in its nameplate, your name in its colours, its emotes rising from you), and
its entrance playing over the screen as the look comes on. A line under it names what the set brings,
each piece lit where the look has it and "coming" where its set is still being made; Emotes and
Entrance play theirs again. A look's own pieces are found by its id: the skin of family `look`, a
nameplate the looks server lists with `look` (or the app's own of its id), an emote pack and an
entrance whose `look` it is (or of its id).

**A preview shows; it never grants.** Nothing on the stage is worn, sent or chosen: the stream's
scene, OBS and the other players see nothing of it, and every use of a premium piece in a session
still needs its ownership proof, checked by the host (server/looks/README.md, "Ownership proofs").
A look that is not here is only the server's public picture of it: its pack (scenes, alerts, music,
typeface) is never fetched for a preview. Skins, emote packs and entrances are drawn from the signed
files the apps keep to show other players' pieces in a session anyway, so a preview hands out nothing
a session does not; on the phones the skin of "New this week" travels to the app as a small picture,
in memory only, never written to a file.

## Looks

**Settings → Stream scenes → Look** gives the scenes another look: other colours, a
background picture of its own and music of its own, in the app's stream and in OBS alike.
The app's own look is always there; others come as look packs, one `.psrptpack` file each.
The project's looks are sold on Ko-fi, and supporters get all of them while their
membership runs (see [supporters](supporters.md)). **Install a look…** takes such a file; a
click on a look uses it, the bin removes it. **From the project**, below the installed ones,
lists the project's looks that are not here yet (or newer than the one here), newest first: a
supporter, or a buyer whose code covers it, installs one with a click; everybody else finds it
on Ko-fi (`server/looks/psrpt_looks.php`). A new one comes every Friday (see "The look of the
week" below).

- A look sets any of 20 colour roles (`gui/include/scenepacks.h`, `Roles()`): the ground,
  panels, the texts, the accents and the gradient of the big titles. What it leaves out
  stays the app's own. Green, amber, red and LIVE keep their meaning in every look, and the
  QR code stays on light ground so that phones read it.
- Its background picture (1920 × 1080) takes the place of the ground and its glows, under
  everything else; Be right back's blurred game picture stays on top of it.
- Its music replaces the app's own track of Starting soon, Be right back and Thanks for
  watching where it has one; music files of one's own still win when chosen.
- A pack is checked before it is installed: only its fixed file names (a background, a
  preview, one track per scene, the alerts' sounds), pictures that open, colours that are
  colours, sizes within limits. A pack from the project's looks carries who it was fetched
  for (`licensee`: the supporter key's id, or `o-` and a hash of the Ko-fi order behind a
  code) and may carry its terms (`licence`); both stay
  with the installed look and are never shown. It lives in the app's data folder under `scene-packs/<id>`; a newer version of
  the same look replaces it.
- Anybody can make a look of their own in this format; `build/gui/scenepacks-test` checks
  it. The project's own looks are made outside this repository.
- **The project's looks are not open source.** The format and the app are (AGPL); the
  looks themselves are © Nico Sprang (Crypto90), GamerNova.net, licensed to their buyers and to
  supporters for their own streams and videos. They are not in this repository, and a
  fork may not ship them. Each one says so in its `licence` field.
- **Looks of a membership work while it runs.** A look is "included with the membership"
  when its `licensee` (above) is a supporter key's id and its id is not among the looks bought
  here (`looks/redeemed`). It works only while a valid supporter key is set, any valid one,
  checked offline by its signature and date (a withdrawn key cannot be known offline). Without
  one it stays installed and listed with a lock and the line "Included while you're a
  supporter. Renew your membership on Ko-fi, or buy this look on its own.", with a button to
  its own item on Ko-fi; it cannot be chosen, and From the project offers no Install or Update
  for it. If it is the look in use, the scenes and the alerts fall back to the app's own, in
  the app's stream and in OBS alike; it stays chosen (`scenes/look`), the Looks row says why,
  and it comes back by itself, without a new download, once there is a valid key again. The
  app checks at start, whenever the key changes or a code brings looks, and every hour, so
  that a key that runs out while the app is open takes effect (`LiveScenes::CheckSupporter()`,
  `scenepacks::Usable()`).
- **Looks bought on their own stay for good:** those bought on Ko-fi (`licensee` `o-…`), a
  look both bought and installed with the key, looks installed from a file without a
  `licensee`, and the app's own always work.
- **The look's face on the headings:** a look that brings a face (`skin-font.ttf|otf` with
  `skin-font-licence.txt`, see "Alert skins") may set the scenes' big titles in it, the
  streamer's own wording too, with a top-level object
  `"typeface": {"scenes": true, "case": "none", "tracking": 0, "size": 1.0, "weight": 700}`:
  `case` `upper`, `lower` or `none`, `tracking` −2…12 px, `size` 0.8–1.25 times the app's
  heading size, `weight` 100–900; what is out of range or not known falls back, `scenes`
  is off unless set, and without a font nothing changes. Everything smaller (channel, join
  lines, the QR code's text, the "Play with us" cards, the app's name) stays in the app's
  font, and so do glyphs the face lacks. A long title breaks into lines in the app as in
  OBS. The app loads the face for the scenes only (`LiveScenes::theme()`, `typeface`); OBS
  gets it from `/scene/look/font`.
- **The app's name in the scenes** (in the same group): ControlTogether and its icon
  in the corner of each scene. A supporter may switch them off (`scenes/show_brand`);
  without a valid supporter key they always show.

### Upright

A live stream for phones (`docs/live-streaming.md`, "The upright picture") shows the same scenes standing upright,
1080 × 1920, in the app's own look and in every other, also in those made before there was one: the words, the QR code
and the people are laid out anew in the part TikTok and YouTube leave free, and the look's wide picture is cut to the
part that belongs there, over its own ground colour. A pack may say which part, with a top-level object
`"upright": {"x": 0.6, "top": true}`: `x`, the part of the picture's width in the middle (0 to 1, 0.73 if it says
nothing), and `top`, whether its art hangs from the upper edge, with the words below it (else it stands below the
words). A project's look that says nothing gets it from the project's list of looks. The scene is chosen once and
changes on both pictures at the same moment.

### The look of the week

A new look of the project comes out every Friday (since 4 December 2026; before, on Mondays): its day
(`from` in the server's `looks.json`, UTC) is when the server starts listing and handing it out,
and every weekday the app shows is taken from it. The app (`LiveScenes`, the logic in
`gui/src/weeklylook.cpp`, tested in `build/gui/scenepacks-test`) shows it like this:

- **Every card of From the project has its day**, "7 Dec · 3 € on Ko-fi", and the list is
  newest first. Days are written in English, the language of the app's texts, in the order of
  the user's country ("7 Dec" in Britain or Germany, "Dec 7" in the US), so that no weekday or
  month of another language stands in an English sentence.
- **New this week**: a look out within the last 7 days, counted by UTC date as the server does,
  has a ribbon and a glow in its own colour (`colors.accent` where the list gives it or of the
  installed pack; the app's focus colour otherwise: the list carries no colours today, so a look
  not installed yet glows in it). On a card of From the project while it is new; on an installed
  one while it is new and was never chosen here, whose line then says "Not tried yet". Such a
  look comes right after the app's own among the installed ones. The looks chosen at least once
  are kept in `looks/tried`.
- **Next week's look, "Coming Friday"**: the weekday is the one its day falls on. The card comes
  first under From the project (among the installed ones, after the new ones, when From the
  project has nothing to offer, as for a supporter who has every look): the look's tease (a
  picture of 12 × 7 pixels) blurred, a soft veil, a "?" and the hint in italics; below, "Next
  week's look" with its day and "in 5 days", "tomorrow" or "today", or "comes by itself" for a
  supporter whose looks install by themselves. The days are counted to 00:00 UTC of its day, in
  calendar days where the user is: Friday 00:00 UTC is Thursday evening in New York, where it says
  "today" on Thursday. Without a tease the card is a gradient in the app's colours. It leads
  nowhere: there is nothing of the look to show yet.
- **The countdown** under the list: the days left in large, when it comes ("Friday, 11
  December"), and **Tell me on Friday** (`looks/tell_me`), which brings the notice below also to
  somebody who does not use stream scenes. For a supporter whose looks install by themselves it
  says that it installs itself instead, without the button.
- **Install new looks by themselves** (only shown to a valid supporter, `looks/auto_install`, on
  unless switched off): with each list, this week's look when it is not here, then the updates of
  the looks installed, one after the other with the supporter key, as Install does, but without
  using them: choosing one stays with the player. Never while a session runs (a pack of up to 40
  MB read and unpacked could make the stream stutter): it waits for the session to end. A look
  installed here once (`looks/arrived`) and removed is not installed by itself again; the ones
  that came by themselves are kept in `looks/by_themselves`.
- **The notice, once per look**: when the list has a look out within the last 7 days that has had
  no notice yet (`looks/noticed`) and was never chosen here, the main window shows a card on the
  start page with its picture, "New look this week", its name and a line ("Scenes, alerts and music
  of its own for your stream.", for a supporter "Included for you as a supporter."), ending with
  "Next Friday: “<hint>”" when the next look's hint is known. **See it** opens Settings › Stream
  scenes at the looks; a supporter has **Install** instead (the look installs without being used),
  or **Ready to use** once it is here (which opens the looks too); **Not now** closes it. Never
  during a session, over another question, the intro or another page: it waits until the start
  page is free. Only for those who use stream scenes, as far as the settings tell: a look chosen now
  or before (`scenes/look`, `looks/tried`), a look installed, the overlay for OBS on, a stream key
  saved for going live, or Twitch signed in; or who chose Tell me on Friday.
- **When the app asks for the list**: when the page opens, as before; and, without the page, 20
  seconds after the start and every 6 hours while the app runs, but only when a notice or an
  install could follow (stream scenes used, Tell me on Friday, or a supporter whose looks install
  by themselves), and never during a session (then once it is over). Every hour the app also looks
  at the date: a new day changes what is new and the days left, and once next week's day has come
  the list is asked for again.

**Why next week's look cannot leak.** Until its day the server treats the look as one that does
not exist: its pack and its preview answer 404 "no such look" / "no such preview", as for any
unknown id. The list tells only `"next": {"from", "hint", "tease"}` of the soonest look after
today that has its pack and a hint: never its id, name, version, size, Ko-fi item or preview.
The hint is one line of at most 80 characters, and the server drops one that has the look's name
or id in it. The tease is at most 12 × 7 pixels and 2 KB, a blur of colour that shows nothing, and
the server hands it on with only the chunks of its picture, so a name or date written into the
file stays behind. `test/server/looks.test.php` fails if any of those leak, in the answer, its
headers or the tease. The app keeps nothing of the next look but what it shows.

### Bought on Ko-fi

A look bought in the project's shop on Ko-fi comes as a **personal code**, not as a file:
right after the payment the project's website e-mails it to the address of the Ko-fi
order, `XXXX-XXXX-XXXX-XXXX`, one code for all the looks of that order.

1. Open ControlTogether 0.7.0 or newer.
2. **Settings → Stream scenes → Look → Redeem a code**: enter the code, choose **Redeem**.
3. The looks it covers show under **From the project** with **Install** (and later
   **Update**); a click installs one and uses it.

- The code works on **up to six installations** of yours: ControlTogether and
  [CryptoPad](https://github.com/Crypto90/CryptoPad) (which wears the controller skins) take one each,
  so three computers with both apps, or six with one. Each installation makes
  an owner token of its own once (32 random bytes, kept in the settings as `looks/owner` and
  never shown) and sends it with the code; the server binds the code to it. A seventh installation
  is refused. On a new computer you redeem the code again.
- **Your purchase is always yours to get back** (0.8.0), with the e-mail address you paid with
  on Ko-fi, never with the code alone. A code that went round gets nobody past its six
  installations.
  - **Lost your code?** Right below **Redeem a code**: type that address and choose **Send me
    a new code**. Every code of that address gets a new one in its place, all in one e-mail to
    it; the old ones stop working, and the computers that used them keep working with the new
    ones (with updates). The app always says the same, "If this address bought looks or a
    membership on Ko-fi, a new code is on its way", so nobody learns which addresses bought.
    Three a day per address.
  - **All six places taken** (a reinstalled system or reset settings count as a new
    computer)? When redeeming says so, **Move it to this computer** shows below: type the
    address, **Send a number**, and type the 6-digit number from the e-mail within an hour,
    then **Move**. This computer takes the place of the one used longest ago (each code notes,
    at most once a day, when it last saw each computer); that one keeps its looks, without
    updates. Five wrong numbers make a number void; three numbers a day per code. No link to
    click: mail scanners open links by themselves.
  - **Remove this computer from my purchases** (in the same group, once this computer has
    redeemed a code): before you sell or reset it, it gives up its places on every code it
    redeemed, so that another computer can take them. Its looks stay installed, without
    updates; a membership's supporter key goes from it, since its place goes too.
  - Codes from orders before 0.8.0 need the address attached once by the project
    (`server/looks/README.md`, `mail`); until then they can be neither replaced nor moved this
    way, and the app says how to free a place instead.
- The app keeps the ids of the looks it redeemed (`looks/redeemed`): a removed look stays
  installable from **From the project**, without the code.
- **A bought look stays yours for good**, also without a membership, and also when it was
  first installed with a supporter key: its id in `looks/redeemed` makes it a bought one.
  Only the looks that came with a membership alone need a valid supporter key (Looks, above).
- Every pack the server hands out for a code names the order (`licensee` above). A pack that
  turns up in public leads to its order, and its code is withdrawn.
- The app sends the code and its owner token only to the project's own server
  (`server/looks/psrpt_looks.php`, built in like the room links), never to another one.
- A code of a Ko-fi **membership** (or one that holds looks and a membership) redeems in the
  same row, or under **Settings → Supporter** where the key goes: its supporter key goes
  there, and renews by itself ([supporters](supporters.md#getting-and-keeping-your-key)).
- How the website makes the codes, and what whoever runs it can do by hand (a code for a
  buyer whose e-mail got lost, attaching the address of an older order, finding and
  withdrawing the code behind a leaked pack): `server/looks/README.md`. The server keeps no
  e-mail address, only a keyed hash of it with each code, and mails only when asked to.

### Alerts in a look

A look can also dress the stream alerts (**Settings → Alerts**: follows, subs, raids and
the rest), in the app's stream and in OBS alike. Whenever a look is in use, the cards take
its panel, text and accent colours. Everything below is optional: a look without it keeps
the app's own sounds and the way the app's cards come and go, and older looks keep working.

- **Sounds:** `alert-<sound>.ogg|flac|mp3`, one per sound the app has: `follow`,
  `subscribe`, `resub`, `giftsubs`, `bits`, `raid`, `channelpoints`, `hypetrain`, `poll`,
  `prediction`, `goal`, `charity`, `shoutout`, `adbreak` and `chat`, each at most 2 MB and
  really of its kind (Ogg, FLAC, or MP3 with an ID3 tag or an MPEG frame). An alert whose
  sound is set to the app's own plays the look's instead, here and in OBS
  (`/alerts/sound/<kind>`); a file of one's own still wins, and so does "no sound".
  **Settings → Alerts** names it: the choice reads "The look's" where the look brings one.
- **How they look and move:** an object `alerts` in the pack:

  ```json
  "alerts": {
    "entrance": "pop",
    "particles": "petals",
    "particleColors": ["#ffc8dd", "#cdb4ff"],
    "glow": 0.4,
    "speed": 0.9,
    "shake": false,
    "kinds": { "follow": ["#ffc8dd", "#cdb4ff", "#fff0f6"], "raid": ["#b8f2d0", "#cdb4ff", "#effff6"] }
  }
  ```

  | Field | Values | Default |
  |---|---|---|
  | `entrance` | how a card comes and goes: `slide`, `pop`, `drop`, `rise`, `zoom`, `swing`, `flicker`, `glitch`, `wipe`, `typewriter` (the big line writes itself) | `slide` |
  | `particles` | what flies around a card, behind it: `sparkles` (the app's six, still), `stars`, `snow`, `petals`, `embers`, `bubbles`, `pixels`, `sparks`, `confetti`, `notes`, `leaves`, `raindrops`, `bats`, `glints`, `bolts`, `none` | `sparkles` |
  | `particleColors` | 1 to 4 colours `#rrggbb`, taken by turns | the look's `accent`, `accent2`, `highlight`, `gradA` |
  | `glow` | 0 to 1: the halo behind a card in the kind's colour; 0.5 is the app's own, above it a wide halo joins | 0.5 |
  | `speed` | 0.6 to 1.6: slower or quicker comings and goings, and particles | 1 |
  | `shake` | a short shake once the big ones are there (raids, hype trains, five gifted subs or more) | `false` |
  | `kinds` | per kind (`follow`, `sub`, `resub`, `gift`, `bits`, `raid`, `points`, `hype`, `poll`, `prediction`, `goal`, `charity`, `shoutout`, `ad`) its colour, second colour and light label colour; the card's bar runs from the first to the second | the app's own |

  Unknown values (and keys) fall back to the defaults and never refuse a pack, so a pack
  made for a later app still opens: a name not known, a number out of its range (held at
  its end), a colour that is not `#rrggbb` (left out), a kind's colours that are not three.

- **How it works:** `scenepacks::AlertStyle()` cleans the object; `LiveAlerts` (`style`,
  also in the data of `/alerts/data`) adds the card's colours from the look's roles and
  takes it anew when the look changes, without restarting anything. How a card moves and
  every particle's place and shape are worked out from the time since it came by one
  script, `gui/src/qml/scenes/AlertMotion.js`, which `StreamAlert.qml` imports and the OBS
  page loads as `/alertmotion.js`, so both look and move the same. The particles are drawn
  shapes (Qt Quick Shapes in the app, SVG in OBS), a few dozen at most; a card that follows
  another comes once the one before has gone.

#### Alert skins

A look may draw the alert card itself: a brass plaque with rivets, a weathered frame with a
candle, an 8-bit window, a CRT terminal. The pack brings the pictures and says how they are
used (`alerts.skin`); it never brings code. Without a skin the card stays the app's own, in
the look's colours.

- **Files** (base64 in `files`, checked like the alert sounds: a file too large, too big a
  picture or not what its name says refuses the pack):

  | File | What | At most |
  |---|---|---|
  | `skin-frame.png` | the card's ground and frame, a 9-slice with alpha; with it the app's ground, border and shadow are off | 2560 × 2560, 1.5 MB |
  | `skin-medal.png` | the `badge` layout's medallion, drawn 300 px across | 1024 × 1024, 600 KB |
  | `skin-texture.png` / `.jpg` | tiled over the frame's middle, under the content | 512 × 512, 512 KB |
  | `skin-icon-<kind>.png` | a kind's icon, drawn as it is; a kind without one keeps the app's | 512 × 512, 300 KB each |
  | `skin-decor-1.png` … `-8.png` | decorations | 2048 px on the long side, 600 KB each |
  | `skin-font.ttf` / `.otf` | the alerts' face (and the scenes' headings, see "Looks") | 1.5 MB |
  | `skin-font-licence.txt` | the font's licence, UTF-8; without it the font is left out | 8 KB |

- **How it is drawn** (`alerts.skin`, every field optional):

  | Field | Values | Default |
  |---|---|---|
  | `layout` | `plaque` (760, icon 200 on top), `badge` (a 300 px medallion over the top third of a 760 px strip that holds the label, the name, the detail line and the bar; a viewer's message below it), and the wide ones `card` (980 wide, icon 176 on the left), `banner` (1240, icon 150), `screen` (1000, a window: the label in its title bar, `pad[0]` high). The project's looks use only the tall `plaque` and `badge` | `plaque` |
  | `frame` | `slice` (insets in image px), `pad` (content insets in drawn px), `scale` 0.25–1 (0.5: art drawn at 2×), `edges` `stretch` or `round` (repeats a pattern a whole number of times) | 48, 36, 0.5, `stretch` |
  | `texture` | `opacity` 0–1, `scale` 0.25–1 | 0.35, the frame's scale |
  | `font` | `label`, `name`, `message`: which texts take the face. `advances`: the face's advance widths for U+0020 … U+00FF in 1/1000 em, 224 numbers (0 where it has no glyph), so a name or a message wraps and shrinks where the face really needs it; without them the app guesses the face a little wider than its own | true, true, false, none |
  | `label`, `name`, `message` | `case`, `tracking` −2…12 px, `weight` 100–900, `size` 0.7–1.6, `italic`, `color`, `outline` {`color`, `width` 0–6}, `shadow` {`color`, `alpha`, `x`, `y`, `blur` 0–24}, `glow` {`color`, `blur` 0–32}; `name` also `gradient` [two colours] | the app's |
  | `icon` | `size` 0.5–1.6, `motion` (`none`, `spin`, `bob`, `pulse`, `swing`, `flicker`), `period` 0.3–20 s | 1, `none`, 2 |
  | `bar` | `style` (`line`, `thick`, `dots`, `segments`, `none`), `radius` | `line`, 99 |
  | `decor` | up to 8: `file` (`skin-decor-N`), `anchor` (an edge or corner, `center`, `behind`; in `badge` of the whole badge, from the medal's top edge to the bottom of what is under the strip), `x`, `y` (its middle from the anchor, px), `w` (its width; its height follows the picture), `rotate`, `layer` (`front`, `back`), `motion` (`none`, `spin`, `sway`, `bob`, `flicker`, `pulse`, `flash`, `drift`, `swing`), `reverse` (the other way round: two gears that mesh), `period` 0.3–20 s, `phase` 0–1, `kinds` (none: all) | – |
  | `titles` | a kind's label words, at most 32 characters; months, tiers and amounts stay | the app's |
  | `backdrop` | `type` (`none`, `vignette`, `rays`, `flash`, `fog`, `scanlines`, `spotlight`, `glow`) behind the card while it is up, `color`, `strength` 0–1, `kinds` | `none` |
  | `big` | `kinds` drawn larger by `scale` 1–1.5, from the card's top edge | none, 1.15 |
  | `chip` | the count chip (gift ×N, months, a hype train's level): `color` its ground, `text` its text | `accent2`, and a text that reads on it (white or the look's `shade`, at least 4.5:1) |
  | `margin` | `top` 0–200: drawn px of room above the card (a crown, a lamp); the card moves down. Whatever the margin, a card (or a `big` kind) that would end below the alerts' 620 px is drawn smaller to fit, at least half | 0 |
  | `screen` | `scanlines`: `true` or `false` for the `screen` layout | on without a frame of its own, off with one |

  Colours are `#rrggbb` or one of the look's 20 roles by name. Values out of range are held
  at their end, values not known fall back; neither refuses a pack. `flash` (backdrop and
  decoration) flashes at most twice and never more often than every two seconds.

- **The big line:** an amount (bits) is never cut, it shrinks to fit beside its unit; a name
  or title takes one line (down to 80 % of its size), then two, and ends in an ellipsis only
  when even that is not enough.
- **Entrances** for skins, each with its exit: `unroll` (opens from its middle line like a
  scroll, a rod at each edge), `stamp` (down hard, then a burst of dust), `flip` (a turn in
  perspective), `assemble` (blocks fly together into it), `mist` (out of a blur and a drift).
- **How it works:** `scenepacks::SkinStyle()` cleans the object and
  `ResolvedAlertStyle()` puts in the look's colours and which files it has; `LiveAlerts` loads
  the font for the alerts only and hands the style to `StreamAlert.qml` and `/alerts/data`.
  `skinLayout()` of `AlertMotion.js` lays the card out once per alert as a list of
  primitives (boxes, the 9-slice, the texture, pictures, texts, the bar), which both
  renderers draw the same; the overlay server hands the files out by their fixed names only
  (`/alerts/skin/<file>`, the font at `/alerts/skin/font`). **Settings → Alerts** says
  which look dresses the alerts, with a way to the Stream scenes page where it is chosen.

## Music

Starting soon, Be right back and Thanks for watching have music: the app's own loops
(`gui/res/sounds/music-*.flac`, 16 bars, made by `scripts/sounds/make_scene_music.py`, safe
to stream) or the player's own files (MP3, Ogg Vorbis or Opus, FLAC, WAV; in order or
shuffled, starting over). **Settings → Stream scenes → Music** has a switch and a volume for
each, and the choice of the built-in track or own files, with the note that only music one
may stream belongs there. Settings: `scenes/music_<scene>_on`, `_volume`, `_source`
(`builtin` or `own`), `_files`, `_shuffle`.

- In the app's own stream `SceneMusic` (`gui/src/scenemusic.cpp`) decodes with FFmpeg
  (`gui/src/sounddecoder.cpp`) a quarter of a second ahead into the stream's mix
  (`live::Engine::PushMusic`), fading in and out over 1.5 s when the scene changes. A single
  FLAC or WAV loops sample-exact; an MP3 may have a tiny gap at the loop.
- In OBS each scene page plays it with Web Audio (`AudioBufferSourceNode`, `loop` for a
  single track). The overlay server hands out the files only by scene and number,
  `/music/<scene>/builtin` or `/music/<scene>/<n>`, never by path. The exported OBS layout
  runs a scene's page only while its scene is shown, so its music starts with it.
- A file that cannot be played is skipped; when none can, the app's own track plays and
  the settings page says so. Nothing about it shows on the stream.

## How it works

- `gui/src/livescenes.cpp`: the data, the texts, the QR code (Project Nayuki's
  generator, `third-party/qrcodegen`), the JSON for the pages.
- `gui/src/qml/scenes/StreamScene.qml`: the scenes in QML, drawn at 1920 × 1080 into the
  live overlay of `StreamView.qml`; while one is up, `captureLiveFrame` leaves the game
  out of the stream's picture. Needs the Vulkan renderer, like the display.
- `gui/res/overlay/scene.html`, `scene.css`, `scene.js`: the scenes for OBS, served by
  `OverlayServer` with `/scene/data`, `/scene/qr.svg`, `/scene/game.jpg`, `/scene/logo.svg`
  and the font; live data and the lobby's webcams come over the page's one connection
  (`feed.js`, a WebSocket at `/feed?scene=1`), so that several sources in one OBS do not wait for
  each other (`test/overlaypages.mjs` opens them all in a browser). Names and texts
  only ever go in as text, never as HTML. The server answers on this computer only, at
  `localhost` or `127.0.0.1` with its port, and no other web page that is open there
  (`gui/include/localhttp.h`, the automation interface's rule).
- The font is Plus Jakarta Sans (SIL Open Font License, `gui/res/fonts/OFL.txt`).
