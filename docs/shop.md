# The shop

ControlTogether's own shop, browsed like a store: every look, its whole set, controller skins,
nameplates, emote packs, entrances and the bigger things (any four skins, a year as a supporter).
It sells nothing itself: each thing is bought on the project's Ko-fi, whose e-mail brings a code.
The shop shows what there is, says which Ko-fi item and option to choose, and takes the code back.

## Two ways in

- **For a friend** (the friends panel, a friend's menu or chat: *Give a gift*): the gift shop. It ends
  with the code wrapped in one of three papers and sent into the friend's chat (docs/friends-protocol.md
  "Gifts"); a linked Ko-fi purchase nobody uses yet goes without a code (docs/kofi-link.md).
- **For oneself** (Settings › Controller skins and Stream scenes: *The shop* and *Shop*; a piece of a
  look's page: *Get it*): the same shop. It ends with *Redeem*, and *Wear it* leads to where the
  piece is worn. In a web browser there is only the gift shop: the page redeems nothing (skins and
  looks are worn in the apps).

Settings list only what one owns (and the free colours); everything else is in the shop.

## Single pieces or everything (1.3.5)

The shop says at once that there are two ways, in a bar at its very top (`renderWays` in `web/js/shopview.js`, the
`waysBar` in `Shop.qml`): **Buy single pieces** (pay once, yours for good, from 2 € a piece) and **Unlock everything**
(from 4 € a month, while the membership runs); each leads to its part. Under the banner, **Everything, every week**
shows the three memberships on Ko-fi (Supporter ♥ 4 €, Streamer ★ 9 €, Venue 29 € a month: `MEMBERSHIPS` and
`KOFI_TIERS` in `web/js/shopmodel.js`, one Ko-fi page with each tier's Join) and **A year of everything** (40 € once,
the shop's `year` item, no renewal). Each card has a picture of what it unlocks, moving only while the section is
seen (`web/js/memberart.js`, `MemberArt.qml`): the newest looks fanned out, one in a gold frame, four controllers
lighting up, twelve months round "52 looks"; Supporter's border goes round in the brand's colours.

`membershipView()` decides: `offer` for oneself, `member` for a supporter (the bar says everything is theirs while the
membership runs; the same cards, to change the tier or to see what there is: until 1.3.8 a supporter saw none), `gift`
in a gift shop (the year alone: Ko-fi gives no tier to somebody else), nothing on another shelf or while searching. The
last tab, for oneself **Memberships**, has the same cards above its shelf (`only: "more"`). Settings › Supporter's **See the memberships** opens the shop there (`what: "memberships"`).
**For a time, paid once** (1.3.9): where the server's list offers them (`memberships`, from its `memberships.json`), each
tier can be given, or bought for oneself, for 1, 3, 6 or 12 months. A gift shop shows the tiers as cards and the lengths on
a tier's page (`memberTiers()`, `memberLengths()`); one's own shop has them under the monthly cards (**Rather pay once?**).
Each is an item `member:<tier>-<months>` (`friends/gift.js`, `gui/src/friendgift.cpp`; Supporter for twelve months is the
`year`), with the length as the variation to choose on Ko-fi. Owning a membership never stands in the way of giving one: it is
one of its own with a code of its own, and its days begin when the code is redeemed (`server/looks/README.md`).

The words always say it: a piece bought on its own stays for good; a membership unlocks only while it runs.

The cards of a shelf stay still until pointed at or focused (1.3.5): a look's scenes, a nameplate's ring and an
entrance move on the card under the pointer alone (`whileSeenAndHeld()` in `web/js/inview.js`, `held` in
`GiftPicture.qml`), so a row never flickers; the banner and an item's page still move by themselves.

## What it shows

- **The newest looks**, large and one after another: the whole set at once as this week's look's window
  shows it (`LookShowcase.qml`, `web/js/setshow.js`): its skin in the look's light, its emotes round it,
  your arrival with its entrance, you with its nameplate, each named, over the look's background without
  words (the server's `ground`); its pieces, *Give the whole set* or *Pick a piece*, and *Listen* to a piece
  of its music.
- **The next look**, still to come: its day and hint, nothing that names it (its skin and pieces
  neither, docs/stream-scenes.md "The look of the week").
- **Purchases not used yet** (a linked Ko-fi e-mail): give one, or use it here.
- **Shelves**: full sets, looks, nameplates, emote packs, entrances, controller skins, bundles; *See all*
  shows one shelf as a grid. A search finds names and lines.
- **The cards** show what one gets: a look its scenes one after another (Starting soon, then the server's
  other scenes of it), a whole set its skin, three of its emotes and its nameplate on the look's background,
  a nameplate as a friend in the list on its own colours, an emote pack three of its emotes, an entrance
  its banner (arriving while pointed at). A look's piece never stands on a scene and its words.
- **A look's or an item's page**, over the right side: see below.
- **A look made for a skin of its own** (a classic skin out before it, a matching one) names it in the
  list (`"skin"`): its whole set and its look with its skin bring that skin.

## The right side (1.4.0)

Whatever is clicked in the shop opens the same page over its right side (`web/js/shopstage.js` and `buildPage()` in
`web/js/shopview.js`; `ShopStage.qml` and `pageBox` in `Shop.qml`). Until 1.3.9 each kind had its own: a look's scenes
under "What you get" whatever was chosen, a whole set without its emotes and entrance, an entrance's *Hear it* far below
its picture, nothing at all for a skin or a membership. From top to bottom:

- **Its name**, always there, with the way back.
- **The stage**: the thing itself, large and moving, with its sound's button on it, at the top right. Always as high,
  whatever stands on it: what is under it never jumps. In its lower part there is more of the piece: a look's scenes and
  alerts (one after another, a click stays on one), a pack's eight emotes (a click plays one with its sound), a skin on
  a PS5, PS4 and Xbox controller. Any four skins show four of them, a membership its picture from the shop's cards and
  under it what it brings.
- **The row of its pieces**, on a look's page: All, Look, Skin, Nameplate, Emotes, Entrance (`stagePieces()` in
  `shopmodel.js`). A click shows that piece on the stage; what the chosen way does not hold is dimmed and says *Not part
  of your choice*. **Looking never chooses.** Choosing a way brings its piece on the stage (`stageStart()`).
- **The ways to get it**: the whole set in a row of its own (9 €), under it the look with its skin and the look alone
  (5 €, 3 €), then its nameplate, emotes and entrance (2 € each); a membership's lengths side by side.
- **The code**, and for a friend the paper and a few words.
- **The button for what comes next**, always at the bottom (`nextStep()` / `nextStep`): buy it, with the option to choose
  on the look's Ko-fi item over it; once a code is being typed, *Redeem* or *Send the gift*; once it is one's own, *Wear it*.

The catalogue's words are a giver's ("theirs for good"); one's own shop says them to oneself (`ownWords()`), and a gift shop
says a piece's words of the friend (`theirWords()`).

## Sound, only when asked

Every preview is quiet until it is asked to sound, and never sounds by itself or under the pointer:

- **The shop**: on the stage, where the piece is. A look has *Music* and, where the looks server has them (its show
  `sounds`, `<id>-sounds.mp3`: four of its alert sounds one after another), *Alerts*; an emote pack's
  *Hear it* plays its eight once through with their sounds, and a tap on one emote plays that one; an
  entrance's *Hear it* has it arrive again with its sound. Looking at another piece stops it.
- **New this week**: a small speaker beside its ×, off whenever the window opens; on, the look's music plays,
  the same piece the shop's banner plays with *Listen*, until it ends, a second click or the window closes
  (1.3.6; before, it played the entrance's and the emotes' sounds). The phone and TV apps fetch it through
  the app (`LiveLooks` call `music`): their notice page loads nothing from elsewhere.
- **Your style**: choosing an emote pack plays its eight once with their sounds, a tap on an emote plays it,
  choosing an entrance has it arrive with its sound.

One sound at a time (a new one stops the one before, a look's music too), as loud as in a session, and none
with *Emote sounds* off under Your style (the buttons say so). A sound stops with its window or page. The
sounds are the packs' and entrances' own (`LiveAlerts::hearEmote()`, `hearEntrance()` in the apps for
computers; `web/js/hearing.js` on the page, which the phone and TV apps show).

## Long lists stay quick

The shelves, Controller skins and Your style make their cards as they come on the screen, top to bottom
(`controls/LazyGrid.qml`; on the page `web/js/inview.js` and `content-visibility`), with a quiet placeholder
of each card's size until its piece is drawn (`controls/Shimmer.qml`, `.gift-pic.wait`: never a box in a
colour of its own). A card moves only while it is on the screen. Pictures and skins' files come a few at a
time, the latest asked first (`Lanes`). The looks' emote packs and entrances are read once a file, their
recorded motion found as it first plays, and nameplates once a change of the list (`controls/pieces.js`,
`addPlatesOf()`): reading and checking all of them for every card froze the app as the catalogue grew.
`scripts/appshot/bench.sh` (desktop) and `scripts/appshot/shopbench.html` (page) measure it with the
catalogue many times over.

## Never twice

- For oneself, what one owns says *Yours* (a supporter's: *Included*), and nothing of it can be bought.
- For a friend, what they own says *Has it* (docs/friends-protocol.md "Owned": their apps tell their
  friends, unless switched off under Settings › Friends & chats › *Show what I own*).
- A whole set of which some pieces are owned already says which, and what the rest costs on its own.
- Kindred (Bring your friends) is earned, never in the shop, never a supporter's.

## Where it lives

- The choices, once: `web/js/shopmodel.js`, the same file word for word as
  `gui/src/qml/controls/shopmodel.mjs` (`test/web/shopmodel.test.mjs`).
- The page and the phone and TV apps: `web/js/shopview.js`, its stage `web/js/shopstage.js`, `web/css/shop.css`; the friends panel
  opens it for a friend, the apps' Controller skins page (`web/js/looksapp.js`, `ctLooks.shop`) for
  oneself, also asked by their Stream scenes page (`look-open-shop`).
- The desktop app: `gui/src/qml/Shop.qml` and its stage `ShopStage.qml`, in `ShopPopup.qml`, from the friends panel and
  `Main.showShop(only, what)`.
- What can be bought: the gift catalogue (`web/js/friends/gift.js` `catalogue()`, desktop
  `friendgift::Catalogue`), from the looks server's list.
