# Music in the room

The host can share the sound of a program on its computer with everybody in the room, as music:
Spotify, a music player, a browser tab. It is a stream of its own next to the game sound and the
voice chat, so every player sets its volume for themselves, switches it off, and hears it lower
while somebody else talks. It works with a console as the game, with this computer as the game,
and in a room for talking only.

## Your own music (from 0.9.8)

**Music… → Your own music…** in the room panel (or **Your music** on the card of what plays)
opens the music player beside the game picture: the track that plays, big, on a wash of its
cover's colours, the bar to move along it, shuffle, previous, play and pause, next and repeat
(off, the whole list, this song), and the list. **Add** takes songs or a whole folder (in the
order of its albums, numbers as numbers), and files dropped on the window go in too: MP3,
FLAC, M4A/AAC, Ogg (Vorbis, Opus) and WAV, with their covers (in the file, or a cover.jpg or
folder.jpg next to it). A song's **⋯** (or a right click) has **Play now**, **Play next** and
**Take out of the list**. The list and how it plays stay for the next session.

Everybody in the room sees what plays on a card in their room panel, in the app and in a web
browser: the cover, title, artist and album, how far it is, and level bars that dance while it
plays. The host hears it too, at their own Music volume.

- **Guests control the music** (in **Music…**, off at first): friends get play, pause, previous,
  next and the bar on their card too. Their presses go to the host's app, which does them (each
  press once; two friends pressing Next at once skip one song).
- **Guests play music to the room** (in **Music…**, off at first): friends get **Music…** too.
  In the app: their own player (files) or a program's sound (Spotify, Apple Music, a player). In
  a web browser: **Play music files…** or **Share a tab's sound…** (Spotify's or YouTube Music's
  web player; Chrome and Edge, where the browser shares a tab with its sound). Theirs goes to
  the host's app and on to everybody; the last who starts plays, the card says whose
  ("Now playing · Mia"), and the host can take over by playing their own. Switched off, a
  friend's music stops at once.
- **Up next**: the card shows what comes next in the host's list, three songs or all. Who may
  control the host's music chooses from it: **Play now** and **Play next**, in the app and in a
  browser.
- **Share your Spotify Jam…** (in **Music…**): start a Jam in Spotify (Premium), copy its link
  (Share → Copy link) and paste it here. Everybody in the room gets **Join the Jam** on the card
  and listens along in Spotify on their own account. Only Spotify's own addresses
  (open.spotify.com, spotify.link) are taken and opened.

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

## How your own music works (from 0.9.8)

- **The player** ([gui/src/roommusicfiles.cpp](../gui/src/roommusicfiles.cpp)): `RoomMusicFiles`
  reads the current file 20 ms at a time on a thread of its own (FFmpeg, `sounddecoder.cpp`),
  encodes it as the room's music (Opus, 128 kbit/s) and hands it to the room as a shared
  program's sound is; the host's own app hears it through `RoomMusicPlayer` as the guests do.
  Tags and covers (JPEG or PNG; WebP only with Qt's WebP plugin, which is in none of the project's
  builds) are read in the background; a cover goes to the room as a square JPEG of at most 320×320
  and 48 KB. What comes from another player is shown only if its first bytes say it is a picture of
  at most 1024 pixels a side (`coplay/imagecheck.h`), as every picture in the room.
- **What plays** (`PacketType::MusicNow`, 0x2E, host to everybody): kind (a program's sound or
  files), playing, a number for each track started, position and length, title, artist, album,
  the cover as a blob, its place in the list, whether guests may control it and play their own,
  and whose it is. Every two seconds while there is music and at each change; the others count
  the position on while it plays.
- **Guests' presses** (`MusicControlUp`, 0x32): play, pause, next, previous, seek, with the
  track they were pressed on; sent three times, acted on once.
- **Guests' music** (`MusicNowUp` 0x34, `MusicUp` 0x33): what theirs is and its Opus frames;
  the host takes the last who started, passes its frames on to everybody else who listens, and
  asks it for its cover. Older apps, pages and relays ignore or pass on all four.
- **The host's list** (`MusicNow::list`): a blob of at most 48 KB (`WriteMusicList`: title,
  artist and length of as many songs as fit), sent again only when the list changes. A choice
  from it (`kMusicPlayIndex`, `kMusicPlayNext`) names the list it was made from
  (`MusicListId`), so a list changed meanwhile ignores it. **The jam** (`MusicNow::jam`) is a
  link the host's app checked; the others' apps and pages open it only if it is Spotify's.
- **A guest in a web browser** (`web/js/ownmusic.js`): files decoded by the browser
  (`decodeAudioData`) and played through the page, or a tab's sound (`getDisplayMedia` with
  audio), cut into 20 ms (`psrpt-music-capture` in `audio-worklet.js`) and encoded with
  WebCodecs' `AudioEncoder` (Opus, 128 kbit/s); its own files are heard here at the Music volume.

## Trying it out

- `coplay-sim host … --music` shares a made-up tune (an arpeggio wandering between left and
  right); `--music-in-streams` lets it into live streams. `coplay-sim guest <invite>` counts the
  music it gets.
- `program-sound-test` lists the programs whose sound can be shared, and with a name captures one
  and says each second how many frames came and how loud it was (`test` takes the made-up tune).
- `PSRPT_TEST_SHARE_MUSIC=<name>` shares the first program whose name or title contains it as
  soon as the app hosts, and `PSRPT_TEST_INVITE_FILE=<file>` writes the host's invite into a
  file: for trying hosting without anybody at the window.
- `coplay-tests` has `net_music_only_to_guests_that_want_it`, `music_now_round_trip`,
  `net_music_now_to_every_guest_with_its_cover` (with the guests' presses) and
  `net_guests_play_music_to_the_room`; `musicfiles-test` plays a folder of WAV files it writes
  itself (order, tags, the folder's cover, the next track, pause, seek, repeat, shuffle); the
  page's tests are in `test/web/music.test.mjs`. The README pictures `stream-menu` and
  `stream-music` show the card and the player (`scripts/appshot`, covers in `data/covers`).
