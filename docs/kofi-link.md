# Your Ko-fi purchases, linked by e-mail (design)

Status: built 2026-12-08 on branch kofi-link; the four decisions at the end were taken as recommended.
Live once gamernova.net runs this `psrpt_looks.php` (one website-repo update, together with `peek`).

## Why

Today a purchase is a code that Ko-fi's order e-mails to the buyer. Whoever types it in gets what it
holds, on up to six installations. That works without any account, but it means:

- on a new device the code has to be found again (or asked for: Lost your code?);
- whatever is bought later needs its own code typed in, every time;
- a gift for a friend needs its code pasted into the gift sheet, because Ko-fi only knows who paid.

Real accounts (a password, an e-mail address on file) would fix all three, but they would break the
promise of the friends ("no account, no e-mail address"), make the operator responsible for e-mail
addresses and passwords, and every self-hosted server would need them too. This design gets the same
three things **without accounts and without passwords**, from what the looks server already has.

## What the server already knows

Every code's file (`codes/<sha256 of the code>.json`) carries `mail`, the **mail mark** of the
order's e-mail address: a keyed hash of it (`PSRPT_LOOKS_MAIL_KEY`), never the address. Lost your
code? and Move already use it: whoever can read that inbox gets a number or new codes mailed. The
server never keeps the codes themselves, only their hashes, and keeps no e-mail address.

## The idea

**Link your Ko-fi e-mail** (optional, per installation): the player types the address they use on
Ko-fi, gets a 6-digit number at that address, types it in. From then on this installation is linked
to that mail mark, and the server lists everything that address bought:

- **On a new device:** link it, and all purchases are there. No code to look for.
- **Something new bought on Ko-fi** shows up in the app by itself (the app looks at start and once a
  day): *New from Ko-fi: Sugar Glaze* with **Use it here** or **Give it to a friend**.
- **A gift:** the gift sheet starts with *Your purchases not used yet*. Pick one, wrap it, send it. No
  code to paste. Buying a new one there still goes through Ko-fi, and it shows up in that list once
  Ko-fi has told the server (seconds).

Codes keep working exactly as now, for everybody who does not link anything, and for friends on older
apps.

## Server (server/looks/psrpt_looks.php, a website-repo update after)

New actions, all for an installation (`owner`, its token), all answered the same way whether or not
the address bought anything (no way to test addresses):

| Action | Fields | Does |
| --- | --- | --- |
| `link` | `owner`, `email` | when the address bought something: a 6-digit number to it, valid for an hour, 5 tries; 3 a day per address, 10 a day per installation |
| `link_confirm` | `owner`, `number` | the installation keeps the mail mark in `owners/<token hash>.json` (`"mail"`); answers as `purchases` |
| `purchases` | `owner` | the linked address's purchases: `[{ref, looks, skins, skin_credits, member, used, most, here, given}]` |
| `use` | `owner`, `ref` | redeems that purchase on this installation (as `redeem`, without the code) |
| `give` | `owner`, `ref` | an unused purchase as a gift: a **new code** for it (as Lost makes one), returned once to this app, which sends it in the chat; the old code from the e-mail stops working, so it cannot be used twice |
| `unlink` | `owner` | the installation forgets the link |

- `ref` is the first 16 hex digits of the code's hash: it names a purchase without being a code. The
  giver's app can compute the same `ref` from a code it pasted itself, and shows such a purchase as
  *Given to Leo*.
- `here`: this installation has it; `used`: how many installations have it; `given`: given away with
  `give` (it stays the buyer's to recover with Lost, as a gift card's does today).
- A code that is given keeps the buyer's mail mark (Lost goes through the buyer, as for gift cards
  now), but no longer counts as *not used yet*.
- Nothing new is stored but the mail mark per linked installation and the number's hash for an hour.
  The address itself is only used to send the number, as Move does.
- The webhook on gamernova.net needs no change: new orders already carry the mail mark. Orders from
  before the marks get theirs with `php psrpt_looks.php mail <order> <address>` (as now).

## In the apps (all four, the same)

- **Settings › Supporter › Bought on Ko-fi** (desktop) and **Settings › Controller skins › Bought on
  Ko-fi** (phone, tablet and TV apps, looks.html): a row **Your Ko-fi e-mail**, with **Link it**. Once
  linked: the purchases as a list (picture, name, *Here*, *Not used yet*, *Given to …*), each with
  **Use it here** or **Give it to a friend**, and **Unlink**. The address is shown only on the device
  that typed it (kept there, never sent again).
- **A banner** where the app's news show: *New from Ko-fi: Sugar Glaze*, **Use it here** /
  **Give it to a friend** / later.
- **The gift sheet:** at the top, *Your purchases not used yet* (when linked); below it the shop as
  now. Not linked: a line *Link your Ko-fi e-mail, and what you buy shows up here*.
- **The page for browsers:** links too, for giving (its gift sheet lists the purchases). Skins are
  still worn in the apps only.
- **Any four skins used through the link** have no code on the device: their skins are chosen with
  `choose` and the purchase's `ref` instead of the code (the credits are kept under `ref:<ref>`).

Where it is: server `server/looks/psrpt_looks.php` (`link` … `unlink`, `choose` by `ref`,
`psrpt_looks_take()` shared with `redeem`), tests in `test/server/looks.test.php`; desktop
`QmlSettings` (`linkKofi`, `confirmKofi`, `refreshPurchases`, `usePurchase`, `givePurchase`,
`unlinkKofi`, `noteGiven`), `ShopCodes` (`Link` … `Unlink`), `settings/BoughtGroup.qml`,
`GiftSheet.qml`, the note in `Main.qml`; page and apps `web/js/kofilink.js` (tests
`test/web/kofilink.test.mjs`), `looksapp.js` (Bought on Ko-fi), `friends/giftview.js` (the gift
sheet), the apps' owner token through `friendsapp.js` (`identity`).

## Safety

- Proof is the inbox, as for Lost and Move: whoever can read the buyer's e-mail can already take over
  their purchases today. Nothing gets weaker.
- A stolen installation token alone gives nothing new: it lists purchases only after the number.
- `give` only for purchases nobody uses yet (`used` 0), so a buyer cannot take back what a friend
  already opened.
- Limits per address and per installation, the same answer always, numbers hashed with the
  installation (as Move's).

## Decisions (taken as recommended, 2026-12-08)

1. **Something new bought on Ko-fi, on a linked device:** ask each time (**Use it here** / **Give it to a
   friend**, one tap), or use it here by itself? Recommended: ask, so that a gift does not land on the
   buyer's own device first.
2. **Giving replaces the e-mailed code** (the old one stops working). Recommended: yes, otherwise the
   buyer could use it as well.
3. **The page for browsers links too** (for giving). Recommended: yes.
4. **Order:** after PR #25 (gifts) is merged and the `peek` server update is live, as one website-repo
   update with `peek`.
