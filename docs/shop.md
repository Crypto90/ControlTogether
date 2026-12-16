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

## What it shows

- **The newest looks**, large and one after another: the look's picture, its skin, the person's picture
  in the look's nameplate, its pieces, and *Give the whole set* or *Pick a piece*.
- **The next look**, still to come: its day and hint, nothing that names it (its skin and pieces
  neither, docs/stream-scenes.md "The look of the week").
- **Purchases not used yet** (a linked Ko-fi e-mail): give one, or use it here.
- **Shelves**: full sets, looks, nameplates, emote packs, entrances, controller skins, bundles; *See all*
  shows one shelf as a grid. A search finds names and lines.
- **A look's page**: each way to get it (the whole set 9 €, the look with its skin 5 €, the look
  3 €, its nameplate, emotes and entrance 2 € each) with the option to choose on the look's Ko-fi
  item, then buy, paste the code (checked first: action=peek), and wrap and send or redeem.

## Never twice

- For oneself, what one owns says *Yours* (a supporter's: *Included*), and nothing of it can be bought.
- For a friend, what they own says *Has it* (docs/friends-protocol.md "Owned": their apps tell their
  friends, unless switched off under Settings › Friends & chats › *Show what I own*).
- A whole set of which some pieces are owned already says which, and what the rest costs on its own.
- Kindred (Bring your friends) is earned, never in the shop, never a supporter's.

## Where it lives

- The choices, once: `web/js/shopmodel.js`, the same file word for word as
  `gui/src/qml/controls/shopmodel.mjs` (`test/web/shopmodel.test.mjs`).
- The page and the phone and TV apps: `web/js/shopview.js`, `web/css/shop.css`; the friends panel
  opens it for a friend, the apps' Controller skins page (`web/js/looksapp.js`, `ctLooks.shop`) for
  oneself, also asked by their Stream scenes page (`look-open-shop`).
- The desktop app: `gui/src/qml/Shop.qml` in `ShopPopup.qml`, from the friends panel and
  `Main.showShop(only, what)`.
- What can be bought: the gift catalogue (`web/js/friends/gift.js` `catalogue()`, desktop
  `friendgift::Catalogue`), from the looks server's list.
