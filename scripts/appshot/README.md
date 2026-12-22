# The README's pictures, rendered

The pictures of the app in the README (`docs/images/screenshots`), its four drawings
(`docs/images/*.png`) and the website's two app pictures are not screenshots: they are rendered
from the app's own QML, the web page and the OBS overlay page, with made-up people, rooms and a
game picture. After a change to the app's look, render them again:

    scripts/appshot/render.sh --website <the website's folder>

That takes about a minute and a half and writes every picture. Without `--website` the website's
copies (`img/app/public-rooms.webp`, `img/app/web-rooms.webp`) are left alone; names after the
options render only those (`render.sh stream-menu drawings`). Nothing of it touches the app's
settings or opens a window.

## Building the renderer once

`appshot` is the intro film's renderer (`scripts/intro/filmshot.cpp`) with the app's drawings of
consoles and buttons, stand-in webcams and the scenes' QR code. It needs Qt 6.6 or newer with its
private headers (Homebrew's or aqtinstall's) and the app's resources next to it, made with the same
Qt's `rcc`:

    cmake -S scripts/appshot -B build/appshot -G Ninja -DCMAKE_PREFIX_PATH=/opt/homebrew
    cmake --build build/appshot
    RCC="$(qmake -query QT_INSTALL_LIBEXECS)/rcc"
    (cd gui/res && "$RCC" -binary resources.qrc -o ../../build/appshot/resources.rcc \
                && "$RCC" -binary overlay/overlay.qrc -o ../../build/appshot/overlay.rcc)

On this Mac the toolchain needs the libc++ headers and OpenSSL 3 (for the skins' signature check):
`-DCMAKE_CXX_FLAGS="-nostdinc++ -isystem /Library/Developer/CommandLineTools/SDKs/MacOSX.sdk/usr/include/c++/v1"
-DOPENSSL_ROOT_DIR=/opt/homebrew/opt/openssl@3`.

`render.sh` looks for it at `build/appshot/appshot` (or `APPSHOT=`). The web page, the OBS overlay
and the drawings are taken by Google Chrome without a window (`CHROME=` for another path);
`ffmpeg`, `cwebp` and `sips` (macOS) cut and convert.

## What makes which picture

| Picture | From |
| --- | --- |
| `start-page`, `host`, `public-rooms`, `settings` | `shot.qml` with `page=start`, `host`, `rooms`, `settings:live`: the app's `Main.qml` |
| `playing`, `stream-menu`, `who-plays`, `arrange`, `twitch-elements` | `shot.qml`, `page=stream…`: the stream view over the game picture (`data/game/tower.jpg`) |
| `chat`, `friends`, `overlay-options` | the same; these are windows of their own in the app (Qt.Tool), so `shot.qml` keeps them hidden and puts their page into the picture where they stand |
| (no picture in the README yet) | `settings:sources`, also `:demotrain`, `:all`, `:add`: Browser sources. The web pages on it are drawings, `data/pages/<name>.qml`, shown by a stand-in for Qt WebEngine (`qml/QtWebEngine`); the list is `data/sources.json`, run by the app's own `gui/src/websources.cpp`, and `providers.cpp` answers for TikNova with `data/tiknova.json` |
| `stream-scenes` | `scene.qml`: the app's `StreamScene.qml`, Starting soon and Thanks for watching |
| `web-rooms` | `page.py`: the page in `web/`, its room list (`?rooms=`, taken on localhost only) answered with the same rooms |
| `clip` | `clip/clip.mjs`: the page's window *Your clip* (`web/js/clip/dialog.js`) with a real clip in it, see below; only with `--website` |
| `obs-overlay` | `obs.py`: `gui/res/overlay/index.html`, served as the app's overlay server serves it, over the game picture |
| `use-cases`, `how-it-works`, `quick-start`, `play-modes` | `drawings.html`, with the app's icons, console drawings and controller pictures |

## The stand-in data

The app's QML talks to C++ objects (`Chiaki`, its settings, the window, the session, live
streaming, Twitch, friends, …). Here they are QML objects in `qml/org/streetpea/chiaking/`:

- `stand-in.py` writes `*Base.qml` from the app's headers: every `Q_PROPERTY` with an empty value
  of its type, every `Q_INVOKABLE` as a function, every signal. **Run it after the app gained
  properties**, or a page reads `undefined` where the app has a value:

      python3 scripts/appshot/stand-in.py

- `Chiaki.qml` fills in the evening of the pictures: Alex hosts "Late night boss practice" on the
  PS5 for Nova (webcam on, talking), Leo (Xbox controller) and Mia (in a browser, PS4 controller,
  webcam on); five
  public rooms; friends and chats; the Twitch channel of `twitch.js` (the made-up channel of
  `TwitchElements::sample()`); the scenes' data as `LiveScenes` builds it. Which page is rendered
  is `Chiaki.page`, so the data can differ per picture (`onAir`, `turns`).
- `providers.cpp` gives the pages the app's `QmlSvgProvider`, webcams from `data/cams/<slot>.jpg`
  and the QR code of the join page (`third-party/qrcodegen`, as `LiveScenes` makes it), and the
  controller skins drawn by the app's own code (`gui/src/skins.cpp`, its `image://skin/` provider) from
  real skin files: every `.psrptskin` in `APPSHOT_SKINS`, checked with `APPSHOT_SKIN_PUBKEY`. A new
  design's mockup is signed with a key made for it (`promo/skins/make-skins.cjs keygen` into a scratch
  folder, then `build --key … --out …`), never the project's content key. `page=settings:skins:sets`
  (the skins page with the looks', the matching and the other families) and `page=gift…` list them in
  `Chiaki.skins`; without `APPSHOT_SKINS` the cards stay empty.
- `data/`: the people's pictures (`people/`) and webcams (`cams/<slot>.jpg`), the game picture
  and the rooms' live pictures. The people are the webcams of the website's "Like on the same
  couch", each in a room of their own with a headset on: `people.html` draws them, `people.py`
  (the first step of `render.sh`) renders them, and says who sits in which room in which colour.
  The game picture is the promotion kit's game scene (`game-only.html?compass=0`), the rooms'
  pictures come from the intro film's game worlds (`game.qml` renders one: `IntroGame` at a
  moment and a world).

Made-up names and addresses only: 203.0.113.x and 2001:db8:: are the documentation ranges.

## Clips, and their videos

`clip/clip.mjs` makes a made-up evening into a real clip (`docs/clips.md`): the four people play the website's game
(its `js/game.js`, picture by picture), their webcams are `people.html`'s, and who presses, talks and throws an emote
when is in `clip/evening.js`. The page's own code then keeps it (`clip.ctclip`), makes its videos and shows it in the
window *Your clip*:

    node scripts/appshot/clip/clip.mjs --site <the website's folder> --out build/clip --looks wide,upright \
         --shot build/clip/window.png=upright:People

Every app opens the `clip.ctclip`, too. The website's "Keep the moment." has such videos, with released looks' skins and
nameplates from their signed files (`--pieces`) and the website's own names (`--names`); what is made with `--pieces`
stays out of the repository.

## How smoothly the lists of premium pieces scroll

`bench.sh` opens the shop (all shelves, or one with `only=<shelf>`), Controller skins (`view=skins`) or Your style
(`view=style`) from `bench.qml`, with the looks server's list and pictures that `shopdata.py` put into
`build/shop-preview` and the skins' files of `build/looks-server/1.3.0/skins`, every list `copies` times over (5 by
default: some 200 or more of each). It runs in a window on the screen (appshot's `window` mode, the scene graph the
app draws with), waits a moment, scrolls down and up at `speed` pixels a second, and prints how long the page took
to make, its first frame and settling, and the frames' times while it scrolls:

    scripts/appshot/bench.sh view=shop only=plates

The window must stay on the screen (a covered one is drawn rarely). Where the time goes: the same command under
`qmlprofiler --include javascript,binding,handlingsignal,creating -o trace.qtd build/appshot/appshot …` with
`FILMSHOT_PROFILED=1` (appshot is built with `QT_QML_DEBUG`; that variable ends it properly, so that the profiler gets
its trace). The page's shop has
its own, `shopbench.html`, served from the checkout's root on this computer (`python3 -m http.server 8765 --bind
127.0.0.1`), `?web=` another copy of `web/` to compare against, at a phone's size in the browser.

## Good to know

- A page is rendered after `FILMSHOT_SETTLE` milliseconds (4000 by default) of its own animations;
  a page caught mid-slide needs more.
- Look at the warnings with `try.sh <page> <out.png>`: it prints each QML warning once. Some are
  the app's own (a binding read before its object is there) and show in the app as well.
- Qt Quick's `MultiEffect` draws nothing in this renderer: the transparent look's shadows under
  the Twitch elements stay invisible, so the Twitch picture uses the glass look.
- The renderer ends without tearing the pages down (`std::_Exit` after the picture is written):
  the app's pages leave windows and loaders behind whose teardown now and then crashed.
- `sips -c` ignores `--cropOffset` and cuts from the middle: cut with `ffmpeg -vf crop=…`.
