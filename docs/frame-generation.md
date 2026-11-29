# Smoother motion: pictures in between

A game that runs at 30 frames a second looks choppy on a 60 Hz screen, and more so in a stream. The app can
make pictures in between, on your own computer, so that it moves like 60. Nothing of it is sent anywhere:
each player decides for themselves.

**Settings → Picture → Smoother motion**, or in a stream the stream menu's **Smoother motion**, next to
Quality. It changes at once, also in the middle of a stream:

| Choice | What it does | Delay |
| :--- | :--- | :--- |
| **Off** (default) | Every picture as it comes. | none |
| **Blend pictures** | Blends neighbouring pictures (libplacebo's frame mixer; **Blend with** picks the kind). Softer motion, no new detail. | almost none |
| **Generate pictures (preview)** | Makes the pictures in between from the motion between two pictures. | about half a picture, see below |

Both need the frame queue: while one is on, the frame queue is used whatever **Frame delivery** says, and
with smoother motion off again, the frame delivery chosen there (Direct by default). The last picture stays
on screen while it changes. Generating needs the **Vulkan** renderer, the default on every system. With
OpenGL, the pictures are blended instead.

## The delay, said honestly

A picture between A and B can only be made once B has arrived, so the stream is shown one picture later
than it could be. What you see moves on from A towards B in the meantime, so it feels like about half a
picture: about **17 ms** for a 30 fps stream, about **8 ms** at 60 fps on a 120 Hz screen. That's fine for
story games, slower games and watching, and noticeable in fast shooters or fighting games. That's why it is
off by default.

## How it works

`gui/src/framegen.cpp` (`FrameGen`), on the graphics card, as libplacebo passes of its own:

1. **The motion, once per pair of pictures.** The brightness of both pictures at about 480 pixels wide,
   whatever the stream's size, and at half and a quarter of that. On the smallest, every motion within
   reach is tried for each point of a grid with one point every 4 pixels. On the two larger levels, the
   motion found there and around it is refined, ending in quarter pixels. Each point is matched
   symmetrically around the moment in between: the motion that makes the first picture, moved back, and
   the second, moved on, agree. The dominant motion of the picture (a camera turning), taken from the
   points that decide clearly, is offered everywhere. That way flat parts such as a sky, which match any
   motion, move with the rest instead of standing still. A vector median smooths the result.
2. **Each picture in between.** Every pixel takes, of the motions of the four grid points around it, the
   one under which both pictures agree best: edges between things moving differently stay sharp. It may
   stand still instead where that agrees clearly better. Both moved pictures are mixed. Where they still
   disagree (something appears from behind something else), it takes the nearer one. Where hardly
   anything moves (a fade, a flicker), it mixes them. Where the motion explains nothing (smoke, a flash),
   it shows the nearer picture unmoved. At a cut, nothing in between at all. What did not change and
   has an edge (a HUD, text) stays as it is.
3. **Onto the screen.** The pictures are made at the stream's own size and in its own colours. The picture
   then goes through the same steps as every picture of the stream: scaling, sharpening (FSR), colours,
   HDR. So it costs the same at any screen size, and looks like the rest of the stream.

In the renderer (`QmlMainWindow::renderFrameGen()`), the queue keeps the picture after the one due. In this
mode the stream is shown one picture late (`qparams.pts`), so that the next picture is there in time.

Frame delivery switches on the render thread at the start of a draw (`QmlMainWindow::syncFrameDelivery()`),
where nothing of the queue is in use: the queue starts a new timeline, and a picture that arrived while it
changed is let go rather than kept. Pictures come in on the main thread, which checks the delivery again
under the lock it changes under. The log has a line for each change: `Frame delivery: frame queue (smoother
motion generate pictures)`.

## What to expect from the preview

- **Good:** camera turns and pans, walking, driving, scrolling, HUDs.
- **Weaker:** very fast motion beyond about 100 pixels between two pictures at 1080p (it falls back to
  the nearer picture there), many small particles, transparent things (fire, glass, rain), and thin
  repeating patterns (fences).
- **A 30 fps game in a 60 fps stream** arrives with every picture twice. Pictures in between don't help
  there yet. Where you can, stream such a game at 30 fps (Settings → Stream quality).
- **Your graphics card does the work:** about 8 ms per new picture of a 720p stream on an Apple M1, much
  less on a discrete card. The renderer has to keep up with your screen's refresh rate: a picture in
  between can only be shown at a refresh between two pictures of the stream.

## Checking it

- **The statistics on the stream** (the stream menu's statistics) show **Made in between: N a second**
  while it runs. For a 30 fps stream on a 60 Hz screen, about 30 is right.
- **The log** has a line every 10 seconds: `Smoother motion: 60 draws a second (6.1 ms each), 58 with
  pictures, 29 of them made in between, 30 pairs, 2 with one picture only`. "Draws a second" below your
  screen's refresh rate means the renderer can't keep up, and then nothing can be shown in between.
- **Measuring it:** a test stream with a bar moving 6 pixels a picture (`coplay-sim host` with a clip made
  by ffmpeg's `overlay=x='mod(n*6,1260)'`) and FFmpeg's `ddagrab` recording a thin strip of the screen at
  every update shows how evenly the bar moves: with vertical sync on a 60 Hz screen and a 30 fps stream,
  steps of half a picture each refresh. A screen at a whole multiple of the stream's rate gets its pictures
  in between at even moments (the draws' phase is followed, `renderFrameGen()`). Restart the test host
  before measuring: one left running on a sleeping Mac sends in bursts.
- The log names any step of a draw that took longer than 100 ms (`Render thread: … took … ms`) and a
  sync of the app's window that waited longer than that (`Sync waited …`). `CHIAKI_MAIN_WATCHDOG=1` logs
  what holds up the app's main thread (only for finding faults: on Windows it made opening a sound
  device hang at the start of a session).
- `CHIAKI_FRAMEGEN_DEBUG=1` logs the queue's timestamps for the first 120 refreshes.
  `CHIAKI_FRAMEGEN_DRYRUN=1` counts everything but makes nothing, to see what the renderer manages
  without it.

## The lab

`scripts/framegen-lab` scores the interpolator on 60 fps clips. It takes frames 1 and 3, 3 and 5, and so on,
as a 30 fps stream would have them, and compares each picture made in between with the real frame 2, 4, ...
(PSNR of the brightness), next to what blending and repeating would score:

```bash
cmake -S scripts/framegen-lab -B build/framegen-lab -G Ninja && cmake --build build/framegen-lab
```

```bash
VK_ICD_FILENAMES=/Applications/ControlTogether.app/Contents/Resources/vulkan/icd.d/MoltenVK_icd.json build/framegen-lab/framegen-lab --bench 30 --out /tmp/fg CLIP_DIR...
```

On a Mac, point `VK_ICD_FILENAMES` at the installed app's MoltenVK (an app from before 0.9.0 is still named
PSRemotePlayTogether.app). `--set name=value` tries other tuning values (`FrameGen::Tuning`) without
building again. A clip is a folder of PNG frames in order, for example from ffmpeg:
`ffmpeg -i clip.mp4 -frames:v 49 DIR/f%03d.png`.

Scores at the time of 0.9.6 (dB; blending / repeating in brackets): the intro film 56.3 (56.1 / 46.7), a
720p test stream 29.9 (25.4 / 23.6), a camera pan over a game scene with a HUD 44.3 (32.0 / 29.0), the same
four times as fast 42.5 (30.3 / 27.8).
