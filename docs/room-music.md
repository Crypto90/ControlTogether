# Music in the room

The host can share the sound of a program on its computer with everybody in the room, as music:
Spotify, a music player, a browser tab. It is a stream of its own next to the game sound and the
voice chat, so every player sets its volume for themselves, switches it off, and hears it lower
while somebody else talks. It works with a console as the game, with this computer as the game,
and in a room for talking only.

## For the host

The room panel (Play Together, in the stream menu) has **Music…** next to Voice & webcam and
Friends. It lists the programs that have a window (on Linux: the programs that play sound right
now, a player in the tray too), one line each; choosing one shares its sound,
choosing another one switches over, **Stop the music** ends it. The program's sound alone goes
out, nothing else of the computer.

**Music in live streams**, in the same menu, is off at first: most music may not be streamed,
and a Twitch stream with copyrighted music gets muted recordings and DMCA strikes. On, the music
goes into the host's own live stream and into the players' live streams too; off, it stays in
the room. Music that may be streamed is around, StreamBeats for one.

Spotify, Apple Music and the like are for personal listening: playing them to a room is the
host's choice, as with sharing a screen with sound in a call. The app does not build any of
these services in.

What it needs:

| System | How the program's sound is taken |
| --- | --- |
| Windows 10 2004 or newer | the program's own sound and that of programs it started (process loopback), no prompt |
| macOS 13 or newer | the program's sound through ScreenCaptureKit; needs the screen recording permission, as sharing this computer does |
| Linux, SteamOS (PipeWire) | the program's own sound streams, linked to a capture of ours (as for a game's sound), no prompt |

The music goes out as Opus in its music mode, stereo, 48 kHz, frames of 20 ms, about 128 kbit/s
for each player who listens: little next to the picture.

## For the players

While the host shares music, the room panel has **Music on** / **Music off**: off, it is not even
sent to you. **Settings → Voice & webcam → Music** has the **Music volume** (70 % at first) and
**Lower the music while someone talks** (on): while another player talks, the music goes down to
30 % within 150 ms, and back within half a second once they have finished. The page for web
browsers has the same, in the same places.

A player's own live stream carries the music only where the host allows it (see above), at the
level of the game sound.

## How it works

- **The room's protocol** ([coplay/include/coplay/protocol.h](../coplay/include/coplay/protocol.h)):
  `PacketType::Music` (0x2D): a sequence number, then one Opus frame. The host sends it only to
  guests that ask for it with the want bit `kWantMusic`. The host's own player says
  `kMediaMusic` (it shares music) and `kMediaMusicInStreams` (it may be streamed). No new
  protocol version: relays pass unknown packets on, older apps and pages ignore them, older
  hosts drop the want bit.
- **The host** ([gui/src/pcsource.cpp](../gui/src/pcsource.cpp)): `PcProgramSound` takes one
  program's sound with the code that also takes the sound of a game on this computer
  (`CaptureProgramSound()`), and encodes it with its own settings.
- **The app as a player** ([gui/src/roommusic.cpp](../gui/src/roommusic.cpp)): `RoomMusicPlayer`
  plays it on an output of its own, 60 ms buffered against the network's unevenness and at most
  300 ms behind. Its output opens and closes on the sound device thread
  ([audiodevices.h](../gui/include/audiodevices.h)), never on the main thread.
- **The page** ([web/js/audio.js](../web/js/audio.js)): a WebCodecs decoder into the page's own
  mixer, as for the game sound and the voices.

## Trying it out

- `coplay-sim host … --music` shares a made-up tune (an arpeggio wandering between left and
  right); `--music-in-streams` lets it into live streams. `coplay-sim guest <invite>` counts the
  music it gets.
- `program-sound-test` lists the programs whose sound can be shared, and with a name captures one
  and says each second how many frames came and how loud it was (`test` takes the made-up tune).
- `PSRPT_TEST_SHARE_MUSIC=<name>` shares the first program whose name or title contains it as
  soon as the app hosts, and `PSRPT_TEST_INVITE_FILE=<file>` writes the host's invite into a
  file: for trying hosting without anybody at the window.
- `coplay-tests` has `net_music_only_to_guests_that_want_it`; the page's tests are in
  `test/web/music.test.mjs`.
