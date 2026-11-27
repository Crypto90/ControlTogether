# Stream overlay: third-party parts

The controller visualisation in `cryptopad/` (skins, style sheets and page
templates) comes from **CryptoPad** by Crypto90,
https://github.com/Crypto90/CryptoPad, MIT licence. `pad.js` is adapted from
its `static/controller.js`.

The skins keep their own notices; see the comments at the end of the style
sheets in `cryptopad/static/`. In particular:

- PS5 and PS4 skins: vectorised DualSense and DualShock 4 designs copyright
  (c) CrazyGrape 2021, Creative Commons Attribution 3.0 United States,
  https://creativecommons.org/licenses/by/3.0/us/

The app draws the free colours on the game picture with the same pictures: the
PS5 controller in `controls/PadView.qml`, the PS4 and the Xbox one in
`controls/PadShape.qml` (laid out by `controls/padshapes.js`, as the page's
`web/js/padshapes.js` and `web/pad/`).

The general designs of the controllers and the logos shown on them are the
property of their respective owners (Sony Interactive Entertainment,
Microsoft).

The controller skins of 0.8.1 (docs/controller-skins.md) use none of these
pictures: they are the project's own drawings on its own outlines of the
three controller shapes, with no logos, and come signed in files of their own.
