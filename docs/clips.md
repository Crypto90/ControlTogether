# Clips

Something funny happened: one press keeps the last 30 seconds, and afterwards they become a video, wide or
upright, with the friends who were there. The same in the app for computers, on the page for web browsers and in
the apps for Android and iOS.

From 1.4.0, in every app. On by default; **Settings › General › While streaming › Clips** switches it off (the page: **General**).

**Clip length**, under it: 15 seconds, 30 (the usual), a minute, or 2 minutes; phones, and the page on a phone, up to a
minute. Changed while one plays, it counts from then on, and nothing kept so far is lost.

**Clip key**, under that: press the button, then the key. Letters and digits with Ctrl, Alt or ⌘, or F1 to F24; keys the app
has already are refused with what they do. The usual one is Ctrl+K (⌘K; on the page Alt+K, ⌥K).

### A button of a Stream Deck

1. In the Stream Deck's software put **Hotkey** on a button and give it a key nothing else uses: one of F13 to F24, which no
   keyboard has, or a combination such as Ctrl+Alt+F9.
2. In the app click the button beside **Clip key**, then press the button on the Stream Deck.

| | Where the key works |
| --- | --- |
| Windows, macOS | everywhere while something plays, also with the game or OBS in front (no other program gets the key then). The usual Ctrl+K stays the window's alone, as other programs have it for themselves |
| Linux | in the app's window. From outside: the [local automation](automation.md)'s `clip`, from a script or a plugin that sends web requests |
| The page | while the page is in front |
| Phones, tablets, TVs | on a keyboard or a macro pad at the device; the choice is only there with one. From other apps: Android's broadcast `CLIP`, the Shortcuts action **Save a clip** ([automation.md](automation.md#on-phones-and-tablets)) |

If another program has the key already, Settings says so, and it works in the app's window only.

## What a player does

1. **Save clip** in the stream menu keeps the last seconds (Ctrl+K, ⌘K, or a key of one's own; on the page Alt+K, ⌥K, since
   browsers keep Ctrl+K; with a controller, hold Create and press R3). A note on the game picture says so, with **Open**; the game
   goes on. Everybody in the session reads "Nova saved a clip of the last 30 seconds".
2. **Your clip** shows it, now or later: cut it, choose **Wide** (16:9) or **Upright** (9:16), and what is in it
   ([below](#what-is-in-the-picture)). After a session with clips nobody opened, the start page says once more that they wait.
3. **Save video** makes the MP4; **Share…** on phones, and wherever a browser can hand videos on, opens the system's
   share sheet. 1080p with 60 pictures a second where the game has them, H.264 and AAC, so that it goes everywhere.

Upright has three layouts, each shown as a small picture of the clip itself: **Friends** (the game above, the webcams
below), **Whole game** (the whole picture in the middle, webcams above and below) and **Game only**.

## What is in the picture

| | |
| --- | --- |
| **People** | Each player's webcam, controller and voice, one by one or everybody's; names on their nameplates, plain or none |
| **Picture** | Zoom into the game and drag it to the part that matters, also with the wheel or two fingers; how high it is in an upright clip. Webcams and controllers: drag them along the top or the bottom, make them bigger or smaller; controllers on their player's webcam or in a row |
| **Extras** | A line of text, all the time or for the first seconds; the emotes thrown in the game; entrances; emotes of your own, added at any moment, dragged and sized; the mark |
| **Sound** | How loud the game, the voices and the emotes are |

A controller is drawn with its player's own colour or skin, and its buttons, sticks and triggers move as they did. Whoever
asked to be left out of streams has none of it. The choices stay for the next clip, but for what belongs to one clip
alone: the zoom, the text, the added emotes and who is not in it.

Added emotes are the player's own: the free ones and every pack they have.

The small "controltogether.com" in the corner is how others find the app; supporters can leave it out.

| | Where the clips stay | How many |
| --- | --- | --- |
| Computers | the app's data folder | the last 10, and no more than 2 GB together |
| Phones, tablets, TVs | the app's own storage, not in the backup | the last 5 |
| The page | the browser's memory, until the page is closed | the last 5, and no more than 700 MB together |

## How it is made

A session hands every app its pieces separately: the game's picture as it was encoded, the game's sound, one voice
per friend, one picture after the other per webcam. The clip keeps these pieces for the last 30 seconds in memory,
as they came, and puts them together only when the video is made. So:

- While one plays it costs memory, not graphics: nothing is drawn or encoded a second time.
- The format, the layout and what is in the picture are chosen afterwards, and changed as often as one likes.
- Nothing is written to the disk until somebody saves a clip, and nothing leaves the device.

| Piece | Kept as | For 30 seconds, about |
| --- | --- | --- |
| Game picture | the encoded frames with their times | 56 MB at 15 Mbit/s |
| Game sound and each voice | Opus, or samples where only those are at hand | 1 to 12 MB |
| Webcams | the JPEGs as they come | 5 to 20 MB |
| Controllers: what is pressed | 10 bytes whenever it changes | under 1 MB for four |
| Names, who talks, controllers' skins, nameplates, emotes, entrances | a line (a skin: its signed file) whenever it changes | nothing to speak of |

**Key frames.** A video can only begin at a whole picture (a key frame), so the kept part always begins at one. Where
none came for a long time, the clip keeps from the last one on, up to a limit, and reaches back less far rather than making
the picture stutter. The limit: 200 MB for up to 30 seconds, 350 MB for a minute, 650 MB for 2 (phones: 120 and 200 MB; the
page: half where the device has little memory). A host's own encoder makes one about every 30 seconds. How often a
PlayStation sends one is not measured yet: the app's log says it at the end of each session ("Clips: N whole pictures
came in this session, at most S s apart"). If that turns out to be rare, the host could ask for one now and then
(`StreamSession::RequestIDR`), which skips pictures until it comes.

## How it is built

One rule everywhere, `coplay/clip.h`: the buffer, the clip's file (`.ctclip`), the sound's mix and the MP4 (no build of
FFmpeg we ship can write one). The page has the same in JavaScript (`web/js/clip/core.js`, `mp4.js`);
`test/web/clip.test.mjs` checks both against `clip-vectors.json`, byte for byte.

And one drawing: `web/js/clip/scene.js` says where everything goes and draws all there is over the game, with the page's
own nameplates, controllers, emotes and entrances (`nameplates.js`, `paddraw.js`, `emotedraw.js`, `entrancedraw.js`). The page
and the phones' trim page draw into a canvas. The app for computers runs the very same files (`gui/src/clipjs.qrc`) in Qt's
JavaScript engine, and `clipcanvas.cpp` is the canvas they draw into, so a change there changes every app's clips at once.
These files therefore use nothing of a browser and no newer JavaScript than Qt knows (`test/web/clipscene.test.mjs` looks).

An emote pack, an entrance, a nameplate or a skin is never in the clip's file but for its name (a skin: its signed file, as
it came to the session): the window takes them from what the app has, and asks the looks server for the others.

| | Keeps the pieces | Draws and encodes |
| --- | --- | --- |
| Computers | `gui/src/streamsession_clips.cpp`, `clips.cpp` | `cliprender.cpp` (Qt, FFmpeg's decoders), `h264encoder.cpp` (as for going live), FFmpeg's AAC |
| The page | `web/js/clip/clips.js` | `draw.js`, `make.js` (WebCodecs; Opus where the browser has no AAC encoder) |
| Android, iOS | `mobile/core/src/ctclip.cpp`, fed by the live stream's taps (`ctlive.cpp`) | the page's own trim page in the app (`web/clip.html`, `clipapp.js`); the sound and the file natively (`clip_jni.cpp`, `Clips.swift`) |

The preview and the video are drawn by the same code, so what one sees is what one gets.

- **Two packets** tell everybody (`ClipUp` 0x39, `Clip` 0x3a): who and how many seconds, nothing else. Older versions
  ignore them.
- **WebKit** (Safari 18, iPhones) takes no part of a video's picture: `drawImage()` squeezes the whole one in. `draw.js` draws
  the whole picture and cuts it. Each such drawing is slow there (16 to 23 ms in Full HD), so each picture is drawn once.
- **Encoder run-up.** An AAC encoder puts some silence in front of the sound, each another length. Apple's says how much;
  elsewhere a click is encoded and decoded once to measure it, so that voices stay in time with the picture.
- **The computer's encoder says one thing and writes another.** AMD's on Linux (VAAPI) puts other parameter sets into the
  stream than into its header, and filler behind the pictures; AMD's on Windows may reorder pictures. Both MP4 writers take the
  stream's own parameter sets, leave the filler out and keep each picture's own time. Checked on the cards themselves with
  `cliprender-test` (Windows' Qt has no "offscreen": set `QT_QPA_PLATFORM=windows` there).
- **What it needs.** A computer: nothing; without a usable graphics card the video is made in software, which takes longer. The page: a browser with WebCodecs and an H.264 encoder (tried in Chromium and in macOS's WebKit;
  Firefox not yet; Safari before 26 has no sound for pages at all, so its clips have none either); where there is none, "Save clip" stays away and the settings say why. iPhones and iPads: iOS 16.4. Android: a current
  System WebView.

## Who is in it

- **Leave me out of their streams** counts for clips too: no voice, no webcam, no name, no controller and no emotes.
- Somebody you muted for yourself is not heard in your clips, and the room's music is never in them.
- Everybody is told when somebody saves a clip, also browser guests.

## Trying it

- `build/coplay/coplay-tests clip`, `build/gui/cliprender-test`, `build/gui/clips-test`, the core's `ctclip-test`, and
  `node --experimental-default-type=module --test test/web/clip*.test.mjs`.
- The page against a simulated host: [web-guests.md](web-guests.md#trying-it-on-one-machine), with `--voice --cam A.jpg,B.jpg`;
  `coplay-sim host` prints who saved a clip. The test picture must be 4:2:0, as a console's is.
- The phones: `mobile/android/scripts/clips-check.sh` (the emulator, from Ctrl+K to a video FFmpeg reads) and
  `mobile/ios/scripts/clips-check.sh` (the simulator, with a made-up clip from `test/web/make-clip.mjs`); both run in
  `mobile.yml`.
