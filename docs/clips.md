# Clips (design)

Something funny happened: one press keeps the last 30 seconds, and afterwards they become a video, wide or
upright, with the friends who were there. The same in the app for computers, on the page for web browsers and in
the apps for Android and iOS.

**Status:** design, nothing built yet. What is marked *open* waits for a decision.

## What a player does

1. **Save clip** in the stream menu (a key and a controller combination too) keeps the last 30 seconds. A note on
   the game picture says so, with **Open**; the game goes on. Everybody in the session reads
   "Nova saved a clip of the last 30 seconds".
2. **Your clip** shows it, now or later: cut it, choose **Wide** (16:9) or **Upright** (9:16), and what is in it:
   webcams, voices, names, the small "controltogether.com".
3. **Save video** (a computer, a browser) or **Share** (a phone's own share sheet) makes the MP4.

Upright has three layouts, each shown as a small picture of the clip itself: **Friends** (the game above, the
webcams below), **Whole game** (the whole picture in the middle, webcams above and below) and **Game only**.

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
| Names, who talks, who plays | a line whenever it changes | nothing to speak of |

**Key frames.** A video can only begin at a whole picture (a key frame), so the kept part always begins at one.

| Who | How often one comes | If it is too long ago |
| --- | --- | --- |
| Host sharing a computer, a game computer | about every 30 seconds from its own encoder | ask the encoder (`PcCapture::RequestKeyframe`) |
| Host playing a PlayStation | *not known yet: to be measured with a real console* | `StreamSession::RequestIDR`, which skips pictures until it comes: at most one in 20 seconds, and only where the measuring shows it goes unseen |
| Guest | whenever the host sends one | the host's, not asked for by the clip: each request counts as trouble for Auto picture |

Where none came for a long time, the clip keeps from the last one on, up to a limit in megabytes, and reaches back
less far rather than making the picture stutter.

## Where the pieces are taken (read on 2026-12-19, nothing tried yet)

- **Computers, host:** `StreamSession::CoPlayVideoSampleCb` sees every encoded picture in both host roles, before
  the `local_video_off` return; `coplay::ClassifyFrame` says which are whole. It has no times: the clip uses its own
  clock on arrival.
- **Computers, guest:** `on_video_config` and `on_video_frame` (key flag, the host's `capture_ms`).
- **Sound:** the game in `PushAudioFrame`; while this computer is shared, from `streamsession_pc.cpp`'s Opus (the
  local sound is off there); each voice in `VoiceChat::PushVoice`, the own microphone in `ProcessFrame`.
- **Webcams:** `CoPlayOnCamFrame`, one JPEG at a time per player; today only the latest is kept.
- **Page:** `VideoPlayer.push()`, `audio.js` `post(id, ...)`, `showCamFrame(slot, jpeg)`.
- **Android, iOS:** `ctlive::VideoFrame` sees every role's picture in the core; sound and voices per stream there too.

## What is new to build

- An MP4 writer of our own in the shared C++ (H.264 and AAC in, one file out): FFmpeg on Windows and Linux is built
  without the mp4 muxer, the phones and the page have none. The page gets the same in JavaScript.
- Drawing the clip (both formats, the layouts) and encoding it when it is saved: the computer's own H.264 encoder as
  for going live, MediaCodec, VideoToolbox, the browser's `VideoEncoder`.
- *To check per browser:* H.264 and AAC encoding; where it lacks one, the page says that the app can do it.

## Who is in it

- **Leave me out of their streams** counts for clips too: no voice, no webcam, "Player N".
- Everybody is told when somebody saves a clip, also browser guests.
- *Open:* a switch for the host, "Friends may save clips".
