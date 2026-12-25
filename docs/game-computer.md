# A game computer

A **game computer** is a computer that you play on from another one, as if it were a
PlayStation: a Steam Deck, a Steam Machine, a gaming PC, a mini PC, a laptop, a Mac. It runs
`controltogether-host`, a small program without a window that comes with the app (and on SteamOS and
Linux also as a download of its own, which keeps itself up to date). Before 0.9.0 it was called
`psrpt-host`, and some of its names stayed ([below](#names-from-before-090)). The app on your
other computer finds it on your network, pairs with it once with a PIN, and plays on it:
you see and hear its screen, and your controller is its player 1.

Friends join that session exactly as they join a PlayStation session, in the app or in a
browser, and with **Each their own controller** they are players 2, 3 and 4 there. Whatever
runs on the game computer comes along: Steam and Steam Big Picture, PC games, emulators,
the Xbox app with Remote Play or cloud gaming.

```
 the game computer                  your computer                      your friends
 (Steam Deck, PC, Mac:              (the app)                          (app or browser)
  controltogether-host)
            ── picture, sound ──▶   you see and hear it   ── as from a console ──▶
            ◀── controllers 1–4 ──  your controller + theirs ◀── their controllers ──
```

Everything stays between your computers: the game computer talks only to the app that
plays on it, on your own network (or on an address you give it). Nothing of it passes
through gamernova.net. Like the rest of the project it is open source (AGPLv3) and free.

## What it needs

| System | Picture and sound | Controllers for the players |
| :--- | :--- | :--- |
| **Steam Deck / SteamOS** (Game Mode and Desktop Mode) | Game Mode: the game screen straight from gamescope, without asking. Desktop Mode: its main screen straight from KDE Plasma, without asking (from 1.0.0; before, the system's screen sharing asked on its screen). | Xbox controllers through the kernel's uinput: SteamOS allows it for the user at the Deck. |
| **Linux** with PipeWire | KDE Plasma and GNOME: straight from the desktop, without asking (from 1.0.0). Other desktops: the system's screen sharing (xdg-desktop-portal) asks once on that computer's screen, then remembers. See [What it shares on Linux](#what-it-shares-on-linux). | uinput; `controltogether-host controllers` allows it (it asks for the password through pkexec), or `controltogether-host status` shows the one command that does. |
| **Windows 10 2004+ / 11** | Windows Graphics Capture, the graphics card's encoder. | A small controller driver ([ViGEmBus](https://github.com/nefarius/ViGEmBus), BSD-3-Clause), which comes with the app: the installer sets it up, or `controltogether-host controllers` (Windows asks once for permission). |
| **macOS 13+** | ScreenCaptureKit: allow `psrpt-host` (its program file, named as before 0.9.0) once under **Privacy & Security → Screen & System Audio Recording**. | None: macOS lets programs add game controllers only with a permission Apple gives out itself. On a Mac game computer everybody watches; somebody at the Mac can play with its own controller or keyboard. |

The app on your other computer is the normal ControlTogether, version 0.8.0 or newer,
on Windows, Linux or macOS.

## Setting it up

`controltogether-host` is in every download of the app: as `psrpt-host.exe` next to
`PSRemotePlayTogether.exe` on Windows, inside the Mac app, and inside the Linux AppImage (its
program file keeps its name of before 0.9.0). `controltogether-host install` makes it start
with your login from now on, and starts it now.

**From the app** (0.8.1): **Settings › Game computer › Use this computer as a game computer**
does the same, with one switch: it runs the `install` (or `uninstall`) of the controltogether-host that
came with the app. The page also says what controltogether-host can do on this computer (its picture and
sound, controllers for the players, with the driver or the one command where something is
missing), lists the paired apps with **Remove**, and shows its updates. It asks controltogether-host
itself (`controltogether-host status --json`, one JSON object for the app). On SteamOS, Windows and
Linux the start page asks once: **Play on this computer from your other devices?**, with
**Switch on** and **Not now**. On the other computer, the start page's search card has **Play
on your Steam Deck or PC**, which says these steps and the command below.

**An open app answers the search** (0.8.1): while a computer is no game computer, the app
open on it answers the apps that look for game computers ("host-type:App" instead of
"GameComputer"), so they show a card: *"Steam-Machine has ControlTogether open"*, with
how to switch it on there. Apps of 0.8.0 pass over that answer. It holds UDP 9413 only while
no controltogether-host runs, and gives it up at once when controltogether-host of the same computer asks for it
(controltogether-host does when the port is taken). On Linux and SteamOS it does this by itself; on
Windows and a Mac only after **Say that the app is open here** is switched on in Settings ›
Game computer, since their firewalls would ask about it as soon as the app opens.

On SteamOS and Linux it also comes **on its own**, without the app:
`controltogether-host-<version>-linux-x86_64.AppImage` (and `…-linux-aarch64.AppImage`), much smaller
than the app's AppImage (188 MB with everything the app needs). That one keeps itself up to
date (see [Updates](#updates)).

**Steam Deck / SteamOS** (in Desktop Mode, once): open **Konsole** and run

```bash
curl -fsSL https://github.com/Crypto90/ControlTogether/releases/latest/download/install-controltogether-host.sh | bash
```

It checks that it is on Linux and which processor it has, downloads controltogether-host's own AppImage
of the latest release, checks it against the SHA-256 sum written into the script when the
release was made, keeps it at `~/.local/share/psrpt-host/psrpt-host.AppImage` (named as before
0.9.0) and runs its `install`. Everything is yours alone: no `sudo`, nothing outside your home folder (SteamOS's
system is read-only anyway). Running the command again updates it; a controltogether-host that started
from the app's AppImage until then is replaced by it, and the pairings stay. Then go back to
Game Mode: it keeps running there. Pair your app whenever you like (see [Pairing](#pairing)):
in Game Mode the PIN shows over the game, in Desktop Mode as a notification.

Its commands are `~/.local/share/psrpt-host/psrpt-host.AppImage COMMAND` (or `controltogether-host
COMMAND` where `~/.local/bin` is on your `PATH`: the script puts a link there then, and one called
`psrpt-host`, its name before 0.9.0).

*Or with the app's AppImage*, as before 0.8.1:

1. Download the AppImage from the [releases](https://github.com/Crypto90/ControlTogether/releases/latest) into `~/Applications`.
2. In **Konsole** (with the file name you downloaded):
   ```bash
   chmod +x ~/Applications/ControlTogether-*.AppImage
   ~/Applications/ControlTogether-*.AppImage controltogether-host install
   ```

*Or controltogether-host's own AppImage by hand*: download `controltogether-host-<version>-linux-<cpu>.AppImage`,
`chmod +x` it and run it with `install`. It puts a copy of itself at
`~/.local/share/psrpt-host/psrpt-host.AppImage`, which the service starts; the downloaded
file can go.

**Linux:** the same, with the command or an AppImage. It installs a systemd user unit
(`~/.config/systemd/user/psrpt-host.service`, named as before 0.9.0); its log is
`journalctl --user -u psrpt-host`.

**Windows:** install the app (or unzip it), then in a Command Prompt (the program file is
`psrpt-host.exe`, its name before 0.9.0):

```bat
"%LOCALAPPDATA%\Programs\ControlTogether\psrpt-host.exe" install
```

(Or, with the zip, `psrpt-host.exe install` in the app's folder.) It starts with your Windows
login from now on, as an entry under `HKCU\Software\Microsoft\Windows\CurrentVersion\Run`.
When Windows' firewall asks, allow it on **private networks**. The players' controllers need a
small controller driver, which comes with the app: the installer offers it, and
`psrpt-host.exe controllers` sets it up later (Windows asks once for permission). Updates of the app stop it and start it again by themselves.

**macOS:** in Terminal (the program file is `psrpt-host`, its name before 0.9.0):

```bash
/Applications/ControlTogether.app/Contents/MacOS/psrpt-host install
```

It installs a LaunchAgent (`~/Library/LaunchAgents/net.gamernova.psrpt-host.plist`); its log
is `~/Library/Logs/psrpt-host.log`. The first time something is shared, macOS asks for the
Screen Recording permission for `psrpt-host`.

`controltogether-host install --print` only shows what it would write, and where, without installing
anything. If an app plays on it while you run `install`, the session goes on: the running one
changes to the new version once nobody plays on it.

### Updates

The app on your other computer shows a game computer whose controltogether-host is older than the app
with **Update available** on its card. **Update** there asks one that updates itself to do so;
for any other it says how.

- **controltogether-host's own AppImage** (SteamOS, Linux) updates itself. A few minutes after it starts
  and then every 6 hours it asks GitHub for the latest release, by the same rules as the app's
  own update: only the project's release files, over https, and only a file whose SHA-256 is the
  one the release gives (GitHub's digest of it and the `.sha256` next to it). It downloads its
  own file, never while an app plays on it, puts it in its place in one step and starts anew,
  which takes a few seconds, again only when nobody plays. `controltogether-host update` does it now (the
  running service then starts anew within a few minutes, once nobody plays),
  `controltogether-host set updates off` stops it doing it by itself (`on` again); **Update** in the app
  and `controltogether-host update` still work then.
- **With the app's AppImage** the app's own update brings the new controltogether-host: the update moves
  the service to the new AppImage (its unit says the new file) and starts it anew, not while an
  app plays on it. (Before 0.8.1, an update removed the old AppImage and left the unit pointing at
  it, so the game computer no longer started; the app of 0.8.1 repairs such a unit when it
  starts.) Or switch to controltogether-host's own AppImage with the command above.
- **Windows:** the app's update and the installer stop controltogether-host and start the new one.
- **macOS:** after the app's update, controltogether-host notices that its program was replaced and starts
  anew as the new version once nobody plays on it (launchd starts it again). A controltogether-host of 0.8.0
  does not know that yet: it changes with the next login, or with `controltogether-host install` once more.

#### Updating it from another computer

Since 0.9.8, **Update** on a paired game computer's card works for one that came with the app as
well: nobody has to go to it. Its controltogether-host takes the request and, once nobody plays
on it, has the app there update:

- **The app runs there:** it is told so over a local socket of that user (`appupdatesocket.h`)
  and updates as with its own **Update** button, also where its own update check is switched off.
  An app that sat in the tray starts in the tray again; one in the middle of a session waits for
  its end.
- **No app runs there, Windows or a Mac:** controltogether-host starts the app in the tray
  (`--tray`) and asks it the same; with nothing newer to put in place it ends again.
- **No app runs there, Linux and SteamOS:** no window is opened (in Game Mode one would come up
  over the game). controltogether-host downloads the app's AppImage of the newest release by the
  rules above and puts it in place of the app's AppImage under its own name, so that the service,
  a Steam shortcut and the menu still find it; the service starts anew from it.

A game computer of 0.9.7 or older that came with the app answers that the app there has to be
updated, and the card says how: in the app there, under Settings › Updates & logs. From then on
Update works from afar. Not paired: the card says how to update it there.

## Pairing

The game computer shows up on the app's start page next to your consoles, with a drawing of
its kind and **Not paired yet**. Choose **Pair**:

- On its screen, a notification shows an **8-digit PIN** (Linux and SteamOS desktops,
  Windows, macOS).
- On a **Steam Deck in Game Mode** (and SteamOS on other computers), which shows no
  notifications, the PIN appears in a card over the game instead, drawn by gamescope above
  everything the way MangoHud's overlay is. It goes away once the PIN is used or after
  5 minutes, and it takes no buttons from the game.
- No screen to look at (a computer without a desktop, over SSH), or the notification is closed
  already? Run `controltogether-host pair` on it: it shows the PIN and waits until it is used.
  Where the app is, **Show a PIN** under its Settings › Game computer does the same (from 1.4.7).

Type the PIN in the app. That is all, once per app. The PIN works for 5 minutes and for 5
tries; a new one: **Show a new PIN**, or `controltogether-host pair` again.

After 5 wrong tries the next PIN waits: 1 minute the first time, then 5, 30 and 60
minutes, and there are at most 30 tries in 24 hours. An app that only asks, and never types a PIN,
gets 4 of them, then one an hour. The app says how long it has to wait. A pairing that works starts
all this anew, and so does whoever sits at the game computer: `controltogether-host pair`, or **Show a
PIN** in its app, shows one at once, however many tries went wrong. That one has 5 tries for each
device that asks (25 in all), so one that guesses does not use up yours.

When wrong PINs were typed lately, the card with the next PIN says so, and so do its log and, while
the next PIN waits, `controltogether-host status`. If that was not you, somebody in your network keeps guessing: they get
nowhere at this rate, but look for the device (the log says when).

Only apps in the game computer's own network can pair, see [On the network](#on-the-network).

The PIN never travels over the network. Both sides prove that they know it with a password
key exchange (CPace on X25519), and from it each keeps a key of its own for that app: whoever
listens learns nothing, and one wrong try is all an attacker gets per PIN try. Only paired
apps can ever connect.

`controltogether-host apps` lists the paired apps; `controltogether-host apps remove 2` (its number, or its name)
removes one, and an app that plays at that moment stops at once. The app's card has
**Forget** in its menu, for the other direction.

## Playing

On the start page, **Play** on the game computer's card plays on it alone, like **Play** on a
console. On the **Host…** page it stands among the consoles: choose it, and friends join as
they join a console. **Who controls** has **Each their own controller** for it, as for a game
on this computer: you are player 1, your friends 2, 3 and 4.

**What it shares:** its whole screen, as a console does (on a Steam Deck in Game Mode: the
game screen; on a desktop with more than one screen: the main one). Or one of its windows or
screens: **What it shares…** in the card's menu, or on the Host page under the chosen game
computer, lists what it has, and the app keeps the choice for that game computer. A chosen
window has to be open when you start. The choice is always made here, in the app: nobody has to
answer anything on the game computer's screen (from 1.0.0 also on Linux desktops, see below).

### What it shares on Linux

From 1.0.0 a Linux game computer shares without a question on its own screen wherever its
desktop lets it; the list in **What it shares…** comes from the desktop itself.

| Desktop | What it shares, and how | What the app lists |
| :--- | :--- | :--- |
| **Steam's Game Mode** (SteamOS, Bazzite) | gamescope's picture on PipeWire, as Steam's own recording takes it | The game screen only: Game Mode has one screen and no windows |
| **KDE Plasma** on Wayland (SteamOS's Desktop Mode, Kubuntu, Fedora KDE, …) | KWin's own screen sharing (`zkde_screencast_unstable_v1`, the window list from `org_kde_plasma_window_management`), through the small program `controltogether-capture` | Its screens (the main one first: KDE's first in Display Configuration), **A screen of its own**, and its windows |
| **GNOME** on Wayland | Mutter's own screen sharing (`org.gnome.Mutter.ScreenCast`, the screens from `org.gnome.Mutter.DisplayConfig`); GNOME shows its sharing mark in the top bar | Its screens (the primary one first); GNOME gives its window list to its own screen sharing only |
| **Other desktops** (wlroots: Sway, Hyprland; X11) | The system's screen sharing (xdg-desktop-portal), which asks on that computer's screen once, then remembers | **A window or a screen**, with the line "This desktop asks on its own screen once what to share" |

**KDE Plasma's permission.** KWin lets a program use its screen sharing directly only if it
trusts it. From Plasma 6.8 it trusts every program that is not in a Flatpak or Snap. Before 6.8
(and in Plasma 5) it trusts a program that a desktop file names, by the program file's path, in
`X-KDE-Wayland-Interfaces`. The service and the app run from an AppImage, which is mounted under
a new `/tmp/.mount_…` path each time, so the first time they share they copy
`controltogether-capture` (a few kB, nothing but the C library and libwayland-client) to
`~/.local/share/controltogether/bin/` and write
`~/.local/share/applications/com.controltogether.capture.desktop` (no menu entry), which names it;
KDE takes it in at once (`kbuildsycoca6`). An update of the app puts the new copy in place.
`controltogether-host uninstall` takes both away again. In a Flatpak, KWin trusts neither, and the
system's screen sharing asks.

**A screen of its own** (KDE Plasma): KWin makes an extra screen while the app plays, as large as
the app's picture (720p to 4K; KDE's scale grows with it, so its desktop looks as on a TV of that
size) at 60 frames a second (KWin's own rate for such screens), and shares it; it goes away when
the session ends. With the game computer's TV unplugged (the desktop then has no screen), the game
computer takes it by itself when the app leaves the choice to it, and it is the desktop's only
screen. With its TV on, it is a second screen beside the TV: games and Steam open where they
always do, so move what you play onto it (with **Control the game computer**, by dragging it
over). Not tried on a real game computer yet (see below).

**The mouse pointer** comes beside the picture from KDE Plasma and GNOME (PipeWire's
`SPA_META_Cursor`), also on its own whenever it moves while nothing else changes, and the game
computer draws it into the picture (`gui/include/pccursor.h`): it moves as smoothly as the frame
rate allows. Drawn in by KWin itself, it moved 3 to 4 times a second (a new picture came only when
something else changed). The system's screen sharing is asked for it the same way where it offers
it. Steam's Game Mode leaves the pointer out of its picture altogether (gamescope paints none into
the picture it shares); with **Control the game computer** your own pointer shows where it is.

**Where the system still asks** (other desktops), its question names the app **ControlTogether**
(xdg-desktop-portal 1.19.1 and later, which lets the service tell it so) instead of "an
unidentifiable application". On wlroots desktops, xdg-desktop-portal-wlr can share without the
question: `chooser_type=none` (and `output_name=` the screen) in the `[screencast]` part of
`~/.config/xdg-desktop-portal-wlr/config`.

**What it sends** has settings of its own (from 1.0.0), in **Settings › Stream quality** under
**Game computers**, for all of them: **Picture** 720p, 1080p, 1440p or 4K (its width follows the
shape of what is shared; at first what "This computer" had on the Host page), **Frame rate** 30,
60 or 120, and **Bit rate** **Auto** or **Fixed** (2 to 100 Mbit/s). Auto adapts to the network as
you play (see [Wi-Fi](#wi-fi-and-busy-networks)): it starts where This computer's Auto would (15
Mbit/s at 1080p and 60 frames a second) and grows on a clean link up to 30 Mbit/s at 1080p60, more
for more, 100 Mbit/s at 4K. While friends are in the room, it sends at most 40 Mbit/s, as each gets a copy
over your upload, or what a relay asks for each guest; alone again, your own choice applies. The
Host page says under a chosen game computer what it sends. Before 1.0.0 a game computer used
This computer's Picture and Bit rate and the PS5's frame rate. A game computer before 1.0.0 gets
the picture and frame rate you choose, but keeps the bit rate it starts with. The game computer's
sound is yours as well as your friends'.

**I play on the TV** (on the Host page, or picture and sound off under **Settings › General**)
with a game computer means that you play at its own screen and use this computer for your
controller only. Alone, without a room for friends, the app then asks for the controllers only
(from 1.0.0): the game computer plugs them in and plays, but starts no picture, no sound and no
screen sharing, and leaves its screen as it is. A game computer before 1.0.0 sends its smallest
picture (360 lines, 15 frames a second), which the app does not show. With a room open, your
friends need the picture: it comes as always, and only this computer leaves it out.
`controltogether-pad` (for CryptoPad) always asks for the controllers only.

**Its screen is off:** a game computer whose TV is switched off (or that has no screen plugged
in) has nothing to share. From 1.0.0 the app says so ("steamdeck's screen is off: turn on its TV
or monitor (or plug one in), then play again.") instead of the screen sharing's own words ("The
system's screen sharing said no."). It looks at the desktop's list of screens (`kscreen-doctor`,
`wlr-randr`, `xrandr`) or the kernel's display connectors on Linux and SteamOS, the displays
attached to the desktop on Windows, and whether a Mac's display is active and awake.

### When the connection drops

A Wi-Fi that goes away for a moment, a laptop that changes networks, a router that restarts:
from 1.0.0 the session and the room stay. After three seconds without a word from the game
computer the stream says **Reconnecting to** its name, your friends see **Reconnecting to the game
computer** in the app and in a browser, and the app asks again every second and a half, for up to
a minute. The game computer keeps the session meanwhile (65 seconds), with the players'
controllers plugged in and nothing pressed, so that the game keeps its players; once the app is
back, the picture starts again at its next key frame. Only after a minute without an answer does
the session end, as before ("… does not answer any more."). Both have to be 1.0.0 or newer:
with an older game computer or app, six seconds of silence end the session as before.

One app plays on a game computer at a time. While it is busy its card says who plays.

### Your mouse and keyboard on it

Since 1.0.0, **Control the game computer** in the stream menu's room panel lets your own mouse
and keyboard work on the game computer over its picture, as a remote desktop: point, click,
scroll and type there, in Game Mode and on the desktop, whether friends are in the session or not.
Off at first, then remembered for that game computer. **Ctrl+O** (**⌘O** on a Mac) still opens
the menu. Friends you let control the game computer share the one pointer with you, yours first.
It needs the game computer from 0.9.8 (the app says so with an older one); a Mac game computer
needs the Accessibility permission for `psrpt-host`. Details: [remote-desktop.md](remote-desktop.md#control-the-game-computer).

### Its picture: H.264, HEVC, AV1 and HDR10

From 1.0.0 the app and the game computer agree on the picture's codec when a session starts:
the app says what it decodes and what it wants (**Settings › Stream quality › Game computers ›
Video codec**: Automatic, H.264, HEVC or AV1), the game computer what its graphics card
encodes, and it chooses: HEVC where both can, else AV1, else H.264, as before. HEVC and AV1 are
only encoded on the graphics card; in software they cannot keep up with a game. A game computer
or an app before 1.0.0 always gets and sends H.264.

| Game computer | HEVC | AV1 | HDR10 |
|---|---|---|---|
| Windows | NVIDIA (NVENC), AMD (AMF), Intel and others (Media Foundation) | NVIDIA RTX 40 and later, AMD RX 7000 and later, through FFmpeg's encoders where they open | not yet (see below) |
| SteamOS, Linux | NVIDIA (NVENC), AMD and Intel (VAAPI: the Steam Deck's and Steam Machine's AMD graphics) | NVIDIA, and AMD/Intel where VAAPI has AV1 | not yet (see below) |
| macOS | VideoToolbox | none (Apple's graphics decode AV1 from the M3 on, but encode none) | Apple silicon, macOS 15 |

The app decodes HEVC everywhere (in software where its graphics card cannot), AV1 on a Mac with
dav1d, and on Windows and Linux on the graphics card only (FFmpeg's own AV1 decoder through
Direct3D 11, Vulkan, VAAPI or NVDEC): where its card has none, it does not ask for AV1, and the game
computer sends HEVC or H.264. The FFmpeg that comes with the app and `controltogether-host` on
Windows and Linux has these encoders and decoders from 1.0.0 (`scripts/build-ffmpeg.sh`,
`scripts/ci/setup-windows-cross.sh`; the Mac's is Homebrew's).

**HDR10** (Settings: **HDR**, on at first; it needs the Vulkan renderer, as a PS5's HDR): where
the game computer's screen shows HDR and it can capture it, the picture comes in 10 bits, BT.2020
with PQ, in HEVC Main10 or AV1, and the game computer sends HDR10's mastering and light levels
(`HdrMeta`) before each key frame. The app's renderer shows it as it shows a PS5's HDR: in HDR
on an HDR screen, tone mapped on any other. Elsewhere, and on an SDR screen, the picture stays SDR.

- **macOS** (Apple silicon, macOS 15): ScreenCaptureKit's HDR for any HDR screen (an XDR screen,
  an HDR monitor), made P010 with BT.2020 and PQ on the graphics card where it comes otherwise.
  Its light levels are a Display P3 screen's at 1000 cd/m². Intel Macs: ScreenCaptureKit ignores
  HDR there.
- **Windows**: an HDR screen is captured as scRGB (16-bit floating point, linear light, BT.709's
  colours beyond 1.0). Turning that into BT.2020 with PQ in 10 bits on the graphics card needs a
  colour conversion step of its own, which is not built yet: the picture is SDR (Windows' own
  tone mapping of the HDR desktop), as before.
- **SteamOS and Linux**: neither gamescope's picture (Game Mode) nor the desktop's screen sharing
  (PipeWire through xdg-desktop-portal, Desktop Mode) says that what it gives is HDR, or gives it
  in 10 bits: SDR.

**Friends** get the picture as it comes, H.265 (in HDR) as from a PS5: their apps decode it, and a
browser that cannot gets the host's smaller H.264 picture, as with a PS5. AV1 is for the host
alone: while friends can join, the app asks for HEVC instead (friends' apps and browsers decode
H.264 and HEVC, and an older app would not take a picture it does not know).

Tried on a Mac (2026-12-01): the test picture through H.264, HEVC and HEVC in HDR10 with
VideoToolbox (`build/gui/pcsource-codec-test`), each decoded again whole and from a later key
frame; HDR10 came out as `yuv420p10le` with PQ and BT.2020. The choice of codec both ways, the
Welcome's codec as older apps read it, `HdrMeta` before each key frame and none without HDR are
in `coplay-tests gc_`. Not tried yet: AV1 (no encoder on a Mac), NVENC, AMF and VAAPI's HEVC and
AV1 on real graphics cards, ScreenCaptureKit's HDR on a real HDR screen, and the whole of it
between two computers.

### Your microphone in its games

From 1.0.0, on a game computer with **Linux or SteamOS** the stream menu's microphone button is
**Microphone on <its name>**: your microphone goes to the game computer (as Opus, recorded as the
voice chat records: quiet stretches are left out), which plays it into **ControlTogether
microphone**, a microphone of its own that its games, Steam's voice chat and Discord list among
the others. It is there while an app plays (a PipeWire source of the class `Audio/Source`, made
by the service and gone with the session, also if the service ends unexpectedly); choose it in
the game or program once, or make it the default microphone. Off at the start of a session,
unless **Settings › Sound & Wi-Fi › Console microphone on at the start** is on (**On a game
computer** below it says where the microphone goes); a headset keeps the game's own sound out of it.

**Windows and macOS** have no microphone that a program can add without a driver installed for
it (a virtual audio device such as VB-CABLE or BlackHole): a Windows or Mac game computer says it
has none, and the app does not show the button there.

Tried: the packet both ways in `coplay-tests gc_` (it flows only where both sides say so). Not
tried yet: PipeWire's microphone on a real Steam Machine or Linux desktop, and a game or Steam
picking it.

### Its screen set to your picture

**Settings › Stream quality › Game computers › Match its screen to this one** (off at
first): while you play, the game computer's screen gets your picture's height and frame rate, in
the screen's own shape (a 16:10 screen stays 16:10; the fewest lines that are at least as many
as the picture's, the frame rate closest to it), and goes back after. The game then draws only
as many lines as you see, and nothing is scaled down on the way.

- **Windows**: `ChangeDisplaySettingsEx` on the screen that is shared, only for now (Windows puts
  it back itself when the service ends).
- **macOS**: a display configuration for the service alone (macOS puts it back when it ends).
- **Linux**: KDE Plasma, which is SteamOS's **Desktop Mode** (`kscreen-doctor`), wlroots desktops
  (`wlr-randr`), X11 (`xrandr`); the main screen. GNOME has no tool for it that this version
  knows.
- **SteamOS's Game Mode**: Steam sets gamescope's screen itself (Settings › Display on the game
  computer); there is no supported way to change its output's mode from outside without
  restarting Game Mode, so it is left as it is and the app says so once.

Before a change, the mode it had is written down (`display-changed.json` next to the paired apps).
It goes back when the session ends, before switching between Game Mode and Desktop Mode, and at
the service's next start if it ended without (a crash, a power cut) - but only while the screen
still shows what it was set to: a mode somebody chose since stays. The service's log says what it
set and put back.

Tried: the choice of mode, `kscreen-doctor --json`'s, `wlr-randr --json`'s and `xrandr`'s lists,
and putting back only what still shows, in `build/gui/hostdisplay-test`. Not tried yet: changing a
real screen on any system.

### Waking it from the app

A game computer that sleeps can be woken from the app, as a PS5 in rest mode: its search answers
list the network adapters that wake it from sleep with a magic packet, and the app keeps them
with the pairing. Not found and with such an adapter, its card says **Asleep**, and **Wake up &
play** sends the packet (to every network the app's computer is on and to the address it had)
and connects as soon as it answers, for up to a minute and a half, with a Waking screen.

`controltogether-host wake` lists the adapters and whether they wake it; `controltogether-host
wake on` switches it on for the connected ones (the system asks for permission). It wakes from
sleep, not from being switched off (some computers do over a cable, if their firmware is set
for it), and only on the same network: from the internet, something on that network has to
send the packet.

- **Linux and SteamOS:** through NetworkManager. Over Wi-Fi it needs a chip and driver with
  WoWLAN (`iw phy`), over a cable the adapter's Wake-on-LAN.
- **Windows** (from 1.0.0): an adapter wakes it where its own **Wake on Magic Packet** is on and
  Windows lets it wake the computer (Device Manager, the adapter's Power Management: **Allow this
  device to wake the computer**; `powercfg /devicequery wake_armed`). `wake on` switches both on as
  an administrator. Over a cable this is common; over Wi-Fi only some adapters can.
- **macOS** (from 1.0.0): **Wake for network access** (System Settings, Energy or Battery;
  `pmset -g` says `womp 1`) for its Wi-Fi and Ethernet ports; `wake on` runs `pmset -a womp 1`
  (macOS asks for the password). A Mac on Ethernet wakes; over Wi-Fi it depends on the Mac.

### Game Mode and Desktop Mode (SteamOS)

A Steam Deck, a Steam Machine or another computer with SteamOS (and systems like it with
`steamos-session-select`, such as Bazzite) can switch between Game Mode and Desktop Mode
while an app plays on it, at the game computer or from the app: the stream menu has
**Desktop Mode** in Game Mode and **Game Mode** on the desktop, for the app that plays. Friends
in its room get the same button, in the app and in a web browser, once the host switches on
**Mode switch for guests** under Who controls in the room panel (off at first;
the host always may). It asks first: switching to the desktop closes Steam and the game that
runs. While it switches, the friends see the same switching screen as the host. The game computer switches as Steam's own menu does (`steamosctl
switch-to-desktop-mode` / `switch-to-game-mode`, or `steamos-session-select plasma` /
`gamescope` on older SteamOS).

Steam's own menus can switch modes too (its power menu), so with **Mode switch for guests** off
only the host's controller reaches them (from 0.9.8): while Steam's own screens have the input in
Game Mode (its home and library, or its menu, Quick Access or power menu over a game), the
friends' controllers rest, and they play on as soon as a game has the input again. The game
computer watches gamescope's `GAMESCOPE_FOCUSED_APP` on Steam's display with `xprop -spy` (Steam's
own windows are app 769 there, also its menus over a game) and says so in its status
(`GcStatus::steam_menu`); the app holds the friends' controllers meanwhile. On the desktop the
friends keep their controllers (KDE does not say which window is in front).

Either way the session stays. The app shows **Switching to Desktop Mode** (or to Game Mode)
in the look of its connect screens, and the picture of the new mode comes as soon as it is
up: Game Mode's within a second or two, the desktop's after a few seconds, once the desktop
has started (asked earlier, the system's screen sharing would start with Game Mode's
settings and share nothing for the whole desktop session). From 1.0.0 the desktop's picture is
its main screen, straight from KDE Plasma, without a question on its screen. Where the desktop
has no screen sharing of its own (see [What it shares on Linux](#what-it-shares-on-linux)), the
system's screen sharing asks on the game computer's own screen what to share, the first time
only: somebody there chooses, and the app says so meanwhile with **Choose what to share**; from
there **Game Mode** in the stream menu goes back. Without a picture a minute after the switch,
the session ends.

While an app plays on it, the game computer stays awake and keeps its screen on (a logind
inhibitor on Linux and SteamOS, an assertion on a Mac, Windows' own setting), even when nobody
touches it; afterwards it sleeps as it is set to.

### The controllers there (from 1.0.0)

**What each player holds.** The game computer plugs in the kind of controller each player
holds, where it can: a **DualSense** on Linux and SteamOS (through the kernel's uhid, which the
kernel's own `hid-playstation` driver then drives as a wired DualSense, so Steam, SDL and games
see the real thing), a **DualShock 4** on Windows (through the bundled ViGEmBus driver, which has
no DualSense). Who holds a DualShock 4 gets a DualSense on Linux, who holds a DualSense a
DualShock 4 on Windows; who holds an Xbox or another controller, or plays with the keyboard, an
Xbox 360 controller as before. A Mac has no controllers for the players at all (as before). The
app says which kind each player holds after the controllers it sends; a game computer before
1.0.0 does not read it and plugs in Xbox controllers.

**Motion and touchpad.** A DualSense or DualShock 4 there gets the player's gyro and
accelerometer (as the app's controller reads them) and both touch points; the touchpad's click
is its own button there (on an Xbox controller it stays **Back**, as before).

**What the game sets comes back.** With a DualSense or DualShock 4 there, what the game sets on
it comes back to the player's own controller: the motors (as before, for every kind), and on a
DualSense the **adaptive triggers**, the **light bar** and the **player lights**, on a DualShock 4
the light bar. For the host's own controllers here it is applied as for a PS5 session; friends who
share player 1 get the triggers and the light bar too, a friend with a player of their own the
motors only. A DualSense's haptics (its speaker-driven vibration) do not travel: the game computer
only has the motors' values of a USB DualSense.

**Permissions.** On Linux the DualSense needs `/dev/uhid` for the user, as the Xbox controllers
need `/dev/uinput`: **Set up controllers** in the app, or `controltogether-host controllers`, writes
one udev rule for both (`KERNEL=="uhid", SUBSYSTEM=="misc", OPTIONS+="static_node=uhid",
TAG+="uaccess"`, as Sunshine's) and loads `uhid`. Without it, a player who holds a PlayStation
controller gets an Xbox controller, and the app says why. On Windows the DualShock 4 needs nothing
more than ViGEmBus.

**Each controller here its own player.** Every controller at the host's side is a player of its
own on a game computer (couch co-op), once somebody uses it: the first one used is player 1 (with
the keyboard and anything else), each other one the lowest player that is free, from the same
players 2 to 4 as the friends with **Each their own controller**; a notice says "… plays as player
2", its lights say so too, and the host's place in the room's list shows **P1 P2**. With all four
taken, another controller plays along as player 1. A controller that goes frees its player; when
player 1's goes, the next one used is player 1's. **Disconnect controller(s)** in the stream menu
takes all of them out of the game, as for a console. With a game computer before 1.0.0 the same
happens: it plugs in as many Xbox controllers as there are players.

### Sleep, restart, shut down, Big Picture and games (from 1.0.0)

The stream menu has **Game computer** for the host (never for a friend): **Start Big Picture**,
**Start a game…** (Steam's installed games there, with a field to find one), **Sleep**, **Restart**
and **Shut down**. Each of the last three asks first, says what happens (the session ends, for the
friends too; open programs are closed on a restart or shut down), and the session then ends with
"… went to sleep", "… restarts" or "… shuts down". Where it cannot, a notice says why, and the
session goes on.

How each system does it, as the user controltogether-host runs as (no administrator):

| | Sleep | Restart, shut down | Needs |
| :--- | :--- | :--- | :--- |
| Linux, SteamOS | logind `Suspend` | logind `Reboot`, `PowerOff` (`systemctl` without D-Bus) | logind's own rules: the user of the active session may, without a password (from a user service polkit takes the user's session); asked first with `CanSuspend`/`CanReboot`/`CanPowerOff`, so "challenge" (another user logged in, or a system set up so) is said instead of tried |
| Windows | `SetSuspendState` (sleep, not hibernation) | `InitiateShutdown` (open programs closed, as `shutdown /f`) | the user's own `SeShutdownPrivilege`, which every desktop user has; switched on in the process first |
| macOS | `pmset sleepnow` | System Events' `restart` / `shut down` | macOS asks once on the Mac's screen whether controltogether-host may control System Events (Privacy & Security, Automation); until somebody allows it there, the app is told so |

Its own inhibitor (which keeps it awake while somebody plays) is let go first; logind does not
let one's own inhibitor stop one's own sleep anyway.

Big Picture and games go through Steam: `steam://open/bigpicture` and `steam://rungameid/<id>`,
handed to Steam's own command on Linux (on the display Steam runs on, so the Steam that runs takes
it, Game Mode's too, or the Flatpak's), to the shell on Windows, to `open` on a Mac. The list is
read from Steam's own files there, nothing of Steam's is asked: `steamapps/libraryfolders.vdf` for
every library (other drives, a card), and each library's `appmanifest_*.acf` that is installed
(Proton, Steam's runtimes, its redistributables and SteamVR are left out), by name.

### Player order on a Steam Deck (and with a controller at the game computer)

The game numbers the controllers in the order the game computer has them. On a Steam Deck the
Deck's own controls are always there and come first, so in Game Mode your controller from the
app is most likely the game's **player 2**, and your friends players 3, 4 and 5. The same
happens on any game computer with a controller plugged in. To make yours player 1, change the
order in Steam: with several controllers connected, Steam's Quick Access menu (the **…**
button) and its controller settings let you reorder them. For a game that takes one player
only, it does not matter: every connected controller plays player 1 in most of them.
(Not tried on a Deck yet: please report what Steam shows there.)

## On the network

- The game computer listens on **UDP 9413** (`controltogether-host set port PORT` for another). The
  app finds it by asking the network's broadcast address, the way it finds a PS5. On an iPhone or iPad it asks
  the addresses around its own one by one, about 250 of them: in a larger network, add the game computer by its address.
- On another network (a second router, a VPN, a friend's house): **Add console** on the
  start page, its address, and **A game computer**. It shows up as soon as it answers there.
  Over the internet, use a VPN between the two, or forward UDP 9413 on its router to it.
- **Pair at home**: the game computer answers pairing only from its own network: from
  private and link-local addresses (`192.168…`, `10…`, `172.16…` to `172.31…`, `169.254…`, `fd…`,
  `fe80…`), from the IPv6 network it is in itself, and from Tailscale (`100.64…` to `100.127…`). An
  app that is paired plays from anywhere. To pair from another network, or over a VPN with other
  addresses (Hamachi's `25…`, Radmin VPN's `26…`): `controltogether-host set pairing anywhere`, then
  `controltogether-host install`, which starts the service anew, and pair. Afterwards the same with
  `controltogether-host set pairing local`.
- Your friends never talk to the game computer: they talk to your app, as with a console.
  Your upload carries the game to them, the game computer's upload only to you.

### Wi-Fi and busy networks

From 1.0.0 the link between your app and the game computer looks after itself (both have to be
1.0.0 or newer):

- **Parity.** The app tells the game computer twice a second how much of the picture gets lost on
  the way. From 0.5 % on, the game computer sends a parity packet for every few pieces of each
  picture (every 8 pieces at a little loss, every 3 at 6 % and more), and the app makes a lost
  piece again from it at once instead of asking for it and waiting a round trip. It costs an
  eighth to a third more of the game computer's upload, only while something gets lost. It is the
  same parity co-play's host sends a guest who loses some of the picture.
- **Auto bit rate.** With Bit rate on Auto, the app watches what it gets: how much is lost before
  repairs, pictures it had to give up, and the delay (a queue that fills up on the Wi-Fi shows as
  delay before anything is lost). Too much of any, and it asks the game computer at once for 15 %
  less (more when much is lost), at most once a second; a clean link for three seconds, and it
  asks for more, 8 % a second far below where it went wrong last, 2 % near it, never more than
  half again what the encoder actually sends (a still menu says nothing about the link), between
  a floor (a quarter of where it starts, at least 2 Mbit/s) and its ceiling.
- **Without a stream of key frames.** x264 takes another bit rate as it goes. The encoders on
  graphics cards (VideoToolbox, AMF, VAAPI, Media Foundation) take it only when they start, in
  FFmpeg 9 (NVENC could change it in place where the card allows, with a key frame all the same),
  so the game computer starts them anew, which costs one key frame and a short pause: only for a
  quarter more or less, at most every 10 seconds, the newest wish winning; down after two seconds
  already (for at least 15 % less) where the app loses 6 % of the picture or more, or the rate has to
  fall by more than a third.
- **Real stats.** The stats overlay (Settings › Sound & Wi-Fi: Stream statistics while playing, Detailed; the compact line can show the round trip and the encoder too) shows what
  arrives: the bit rate, the loss before repairs, frames lost, and for a game computer also the
  round trip, the frame rate, and its encoder's bit rate and time for a picture. The stream menu's
  badges show the same bit rate and loss. The app's log says the bit rate whenever it moved a fifth.

## Commands

| Command | What it does |
| :--- | :--- |
| `controltogether-host install` | starts it with your login from now on, and now (`--print`: only show what it would write) |
| `controltogether-host uninstall` | stops it and takes it out again; the paired apps stay for next time |
| `controltogether-host stop` | stops the running one; it starts again with the next login |
| `controltogether-host pair` | shows the PIN for pairing (opening one if none is up, at once also after too many tries that went wrong) and waits until it is used |
| `controltogether-host apps` / `apps remove WHICH` | lists the paired apps / removes one |
| `controltogether-host status` | whether it runs, how it is set, whether picture and controllers are possible |
| `controltogether-host set name NAME` | the name the apps show (nothing: the computer's own) |
| `controltogether-host set kind KIND` | its drawing: `steamdeck`, `steammachine`, `tower`, `minipc`, `laptop`, `macmini`, `macbook` (nothing: found by itself) |
| `controltogether-host set port PORT` | the UDP port |
| `controltogether-host set pairing local` / `anywhere` | from where apps may pair: its own network only (unless set otherwise), or any ([On the network](#on-the-network)) |
| `controltogether-host set updates on` / `off` | whether its own AppImage updates itself (on unless switched off; [Updates](#updates)) |
| `controltogether-host update` | looks for a newer version now and puts it in place (its own AppImage only); the service starts anew as it once nobody plays |
| `controltogether-host targets` | the windows and screens it can share |
| `controltogether-host controllers` | sets up what the players' controllers need, with the system's permission: the controller driver that comes with the app on Windows, the uinput rule through pkexec on Linux |
| `controltogether-host wake [on\|off]` | which network adapters wake it from sleep (Wi-Fi's WoWLAN, a cable's Wake-on-LAN); `on` lets them, through NetworkManager (the system may ask for permission), `off` puts back what the system had |
| `controltogether-host run [--verbose]` | the service itself in this window (what install starts); `--verbose` logs what each player presses |

From the app's AppImage, every command is `ControlTogether-….AppImage controltogether-host COMMAND`;
from its own, `~/.local/share/psrpt-host/psrpt-host.AppImage COMMAND` (the `controltogether-host` in
between works there too), or `controltogether-host COMMAND` with the install command's link. On
Windows it is `psrpt-host.exe COMMAND` in the app's folder, on a Mac
`/Applications/ControlTogether.app/Contents/MacOS/psrpt-host COMMAND`.

Its settings and the paired apps are in `~/.config/psrpt-host` (Linux), `~/Library/Application
Support/psrpt-host` (macOS) or `%APPDATA%\psrpt-host` (Windows), readable only by you.

### Names from before 0.9.0

Until 0.9.0 the program was called `psrpt-host`. What you read and type says
`controltogether-host` since; what game computers set up before then rely on kept the old
name, so nothing changes for them and nothing has to be done:

- the program file: `psrpt-host.exe` on Windows, `Contents/MacOS/psrpt-host` in the Mac app,
  `usr/bin/psrpt-host` in the AppImages; macOS and Windows' firewall show that name;
- what starts it with the login: the systemd unit `psrpt-host.service` (log:
  `journalctl --user -u psrpt-host`), the LaunchAgent `net.gamernova.psrpt-host` with its log
  `~/Library/Logs/psrpt-host.log`, the Windows Run entry "PSRemotePlayTogether game computer";
- its folders: the settings and paired apps above, and its own AppImage at
  `~/.local/share/psrpt-host/psrpt-host.AppImage`;
- the old words still work: `….AppImage psrpt-host COMMAND`, the `psrpt-host` link in
  `~/.local/bin`, and `install-psrpt-host.sh`, the install command's script under its old name
  (the repository under the old name, Crypto90/PSRemotePlayTogether, has it with each release, and
  the AppImages as `psrpt-host-<version>-linux-<cpu>.AppImage`: game computers of 0.8.x update
  themselves from those; docs/releasing.md).

## Removing it

```bash
controltogether-host uninstall
```

(from the app's AppImage: `….AppImage controltogether-host uninstall`; from its own:
`~/.local/share/psrpt-host/psrpt-host.AppImage uninstall`; on Windows `psrpt-host.exe uninstall`.)
It stops, and no longer starts with your login. Uninstalling the app on Windows does the same.
controltogether-host's own AppImage stays where it is until you delete it: `rm -r ~/.local/share/psrpt-host`
(and `rm ~/.local/bin/controltogether-host ~/.local/bin/psrpt-host` if the install command made
those links). To forget the paired apps too, delete its settings folder (above). On Linux,
`uninstall` also removes what KDE's screen sharing needed (`~/.local/share/controltogether/bin/`
and `~/.local/share/applications/com.controltogether.capture.desktop`).

## When something does not work

- **The app does not find it:** is it a game computer at all? Running the app there is not
  enough: switch it on there under Settings › Game computer (or run the command above). An app
  of 0.8.1 open there says so on your start page. `controltogether-host status` on it says whether it runs. A firewall
  has to let UDP 9413 in (Windows asks on the first start; on Linux e.g. `sudo ufw allow
  9413/udp`). On a Mac the app needs **Local Network** under Privacy & Security, as for consoles.
  Or add it by its address.
- **Black picture:** a game in exclusive fullscreen or protected video can stay black on
  Windows (use borderless or windowed). On a Mac, allow Screen Recording for `psrpt-host`. On a
  Linux desktop other than KDE Plasma and GNOME, somebody has to answer the system's question on
  its screen once. With **A screen of its own** and its TV on, the game is still on the TV's
  screen: move it over, or choose the TV's screen.
- **KDE asks on its screen anyway:** KWin did not trust `controltogether-capture` (a Flatpak, or a
  KDE before 6.8 that did not take its desktop file in): `controltogether-host targets` then
  lists **A window or a screen** instead of the screens, and its log says why.
- **"… screen is off":** its TV or monitor is switched off or unplugged, so there is no picture
  to share: switch it on (some TVs let go of HDMI in standby, and then the computer has no
  screen at all), then play again. Playing with the controller only (I play on the TV, or
  CryptoPad) needs no screen there from 1.0.0.
- **Friends cannot play:** `controltogether-host status` says why (no controller driver on Windows, no
  uinput access on Linux, a Mac); `controltogether-host controllers` sets it up. The app says it too when the session starts.
- **You are player 2:** see [Player order](#player-order-on-a-steam-deck-and-with-a-controller-at-the-game-computer).
- **Some anti-cheat systems** refuse virtual controllers.

## What has been tried, and what not yet

Tried on a Mac (2026-11-25) with `controltogether-host` on the same Mac and its moving test picture
(`PSRPT_PC_SOURCE_TEST=1`): the app found it by itself, a wrong PIN was refused, the right
one paired (`controltogether-host pair` showed the same PIN and saw the pairing), **Play** showed its
picture, the app's own controller arrived as player 1; hosted with **Each their own
controller**, a guest joined, got its picture and sound and pressed as player 2; with the
command-line client all four players arrived. An app that goes quiet ends its session there.
The protocol (finding, pairing, the session, loss of packets, taking over, removing an app)
is covered by the library's tests on every system the CI builds.

Tried for 0.8.1 (2026-11-26), on a Mac and in Linux containers, not yet on a Steam Deck:
the install command in Alpine Linux (busybox `sh` with `wget`, and `bash` with `curl`) against
a local server standing in for GitHub, with stand-ins for the AppImages: a fresh install, again
(nothing downloaded), the next release, a file whose sum is wrong (thrown away, the old one
stays), a missing file, both processors, as root (refused), `~/.local/bin` on the `PATH`, and the
script cut short (nothing runs). controltogether-host's `install` on Linux (Debian, with a stand-in for
`systemctl`): its own AppImage from Downloads (copied to its place, the unit starts that), from
its place, the app's AppImage under a name with a space and a `%`. The app's step after its
update, under `dash`. controltogether-host updating itself, on the Mac with a made-up AppImage and a local
server: the update, a wrong digest, a wrong `.sha256`, no sum, the same version, a pre-release,
a file on another server (all refused); asked by a paired app (an unpaired one is turned away);
a request during a session waits for its end; a session of three minutes was not interrupted,
and the service started anew (exit 75, as for launchd) within a minute after it. controltogether-host's own
AppImage itself is built by the CI only: what is in it, its size, and the PIN over Game Mode
from it are proven there and on a Deck.

Tried for 1.0.0 (2026-12-01), on a Mac only: the protocol of the controllers' kinds, motion,
touch and feedback, power and Steam's games (old and new apps and game computers both ways), the
DualSense's and DualShock 4's report bytes and the reading of Steam's files, by the library's
tests; the app and controltogether-host built for the Mac; the Linux (uhid) and Windows
(ViGEmBus DualShock 4, sleep, shut down) parts built by the CI only. **Not tried yet:** a virtual
DualSense on a real Linux or SteamOS game computer (whether hid-playstation and Steam take it as
the code expects, the feature reports, the calibration), a DualShock 4 through ViGEmBus, the
adaptive triggers and light bar coming back to a real DualSense, sleep, restart and shut down on
any real game computer (polkit on SteamOS, Windows' privilege, the Mac's Automation question),
Big Picture and games through Steam, and two or more controllers at the host as separate players
with a real game.

Not tried yet: a real **Steam Deck** (Game Mode's gamescope picture, Desktop Mode's screen
sharing, uinput there, the player order, whether Game Mode's own sleep respects the inhibitor,
the PIN over Game Mode: its window and its mark were checked on an X server, not under gamescope), **SteamOS** on a Steam Machine, a real **Windows** PC (capture,
ViGEmBus, the Run entry, the firewall question, the installer and update stopping it), a
Linux desktop's systemd unit and notifications, real games, and two different computers on a
real network. Please report how it goes.

Tried for 1.0.0 (2026-12-01), on a Mac only: coming back after a drop, the parity, the bit rate
and the stats are covered by the library's tests (a drop of a second and a half that comes back
with its session and controllers, one that does not, an older app or game computer on either
side, a tenth of the picture lost and made again from parity, the rate within its bounds); the
rate control by tests that play minutes of a link in an instant; this Mac's VideoToolbox at 1080p
and 120 frames a second, 20 → 5 → 20 Mbit/s and up to 100 Mbit/s, one restart each change
(`pcsource-retarget-test`), x264 in place; the Windows and Mac wake settings from their commands'
output (`hostwake-test`). Not tried yet: a real game computer over a real Wi-Fi that drops, the
Auto bit rate on a real busy network, NVENC, AMF, VAAPI and Media Foundation taking another rate
and 120 frames a second (they are built by the CI only), and waking a real Windows or Mac game
computer.

Tried for 1.0.0 (2026-12-01) on the real Steam Machine (SteamOS 3.10, KDE Plasma 6.8.2 on
Wayland, a TV on HDMI-A-1): KWin 6.8.2 lets a program outside a Flatpak use its screen sharing and
window list without any desktop file (as its sources say: from 6.8 only sandboxed programs are
refused); `controltogether-capture list` from a transient systemd unit (the TV as the main screen,
Steam's window), a stream of the TV taken from its PipeWire node with nothing shown on the TV;
`controltogether-host targets` of the new AppImage (the TV's screen and Steam's window, no
question); and the iMac's app playing on it in Desktop Mode: its main screen in HEVC, nothing
shown on its TV. Not tried yet: a KDE before 6.8 trusting the desktop file (KWin's sources of 6.0
to 6.7 compare Exec's first word, made canonical, with `/proc/PID/exe`), **A screen of its own**
on a real game computer, switching between Game Mode and Desktop Mode with KWin's screens, a window
as the target, GNOME (Mutter's interfaces as their documentation and sources describe them: built,
never run on GNOME), and the system's screen sharing naming the app ControlTogether.

## For developers

- What a Linux desktop shares (1.0.0): `gui/include/pckwin.h` (KDE Plasma) runs
  `controltogether-capture` (`gui/capture/`, C and libwayland-client; the protocols' XML files
  from plasma-wayland-protocols, made into code by `wayland-scanner` at build time):
  `controltogether-capture list` prints `kwin`, `screen` and `window` lines separated by tabs and
  `end` (or `none untrusted`, `none no-screencast`, `none no-wayland`); `controltogether-capture
  stream screen [NAME]`, `stream window UUID` and `stream virtual NAME W H SCALE` print the stream's
  PipeWire `node` and keep it until their standard input closes. `gui/include/pcmutter.h` (GNOME)
  talks to Mutter over D-Bus on a thread with a connection of its own. Both give a node on the
  user's own PipeWire, which `PwVideo` takes like gamescope's. Targets: kind `screen` (token: the
  screen's name, `mutter:` and its connector for GNOME), `window` (token: KWin's uuid) and
  `virtual`; handles stay the same for the same screen or window. Tests: `pckwin-test`.
- The protocol: [`coplay/include/coplay/gamecomputer.h`](../coplay/include/coplay/gamecomputer.h)
  (discovery text on UDP like a PS5's, CPace pairing, a Hello sealed with a key from the pair
  key, then co-play's video fragments with Nack and key frame requests, Opus sound, up to four
  controllers, the motors and the game in a status every second). Tests: `coplay-tests gc_`.
- Pairing's limits: `HostStore` (`gui/host/hoststore.cpp`, `hoststore-test`) keeps the last
  day's PINs and tries in `pin.json` (when each was) and opens no PIN while one has to wait.
  `PairWait` then says 0 seconds left, `PairRefuse` "no tries left", each with one more `u32` at its
  end, the seconds until the next PIN; older apps read up to it. `GcMayPairFrom()` says which
  addresses are answered, and `GcPairGate` how often: from one address 5 `PairAsk` at once and then
  one a second, 5 `PairStart` and one every 2 seconds; from all together 20 and 5 a second, 10 and 2
  a second. What is over that gets no answer, before any file or key exchange; the apps send it
  again by themselves. A PIN's card shows once, however often apps ask.
- Updates (0.8.1): a game computer that updates itself says `host-update:1` in its discovery
  text; a paired app asks it with `UpdateAsk` (0x96, sealed with the hello key like a
  `TargetsAsk`), answered by `UpdateReply` (0x97, sealed with the welcome key). The protocol's
  version stays 1: an app of 0.8.0 passes over the line it does not know, and a game computer of
  0.8.0 leaves the packet unanswered (the app only sends it to one that says `host-update:1`). A
  recorded `UpdateAsk` sent again only makes the game computer look for an update.
- What each side can do (from 1.0.0): the app's `GcHello` and the game computer's `GcStatus`
  each end with a `u32` of `GcFeature` bits (`kGcFeatureResume`, `Parity`, `Rate`, `Stats`,
  `PadPlayStation`, `PadMotion`, `PadFeedback`, `Power`, `Launch`, `Hevc`, `Av1`, `Hdr`, `Mic`,
  `DisplayMatch`, `HostDesktop`, `PadsOnly`). A feature is used only when both sides have its bit; older ones
  send nothing there, which reads as none, and ignore packets they don't know. Kept for them: app
  → game computer `Rate` 0xA7, `Power` 0xA8, `Launch` 0xA9, `Mic` 0xAA; game computer → app
  `Parity` 0xB5, `PadFeedback` 0xB6, `HdrMeta` 0xB7, `Stats` 0xB8. The protocol's version stays 1.
- The host's own link (1.0.0, `coplay/src/gamecomputer_client.cpp`, `gamecomputer_server.cpp`,
  `gamecomputer_rate.cpp`):
  - **Coming back** (`kGcFeatureResume` both ways): a game computer whose app was quiet for
    `app_timeout_ms` (6 s) suspends the session for `resume_grace_ms` (65 s): nothing goes out, the
    controllers get one last state with nothing pressed and stay plugged in. The app, quiet for
    `reconnect_after_ms` (3 s), sends its own `GcHello` again with a new nonce and `take_over` every
    `reconnect_interval_ms` (1.5 s) for `reconnect_ms` (60 s). The same app, the same picture
    (target, height, frame rate), `take_over` and the bit in both Hellos: the game computer answers
    with a new `Welcome` (new keys, a new connection id, the status of now) and asks the encoder
    for a key frame, without `on_session_request`. A packet on the old keys while suspended takes
    the session back as it was. Anything else is a new session, as before. The room tells its
    guests in `StreamInfo`'s spare 7 (`kGcSwitchingReconnecting`, 5 in `gc_switching`); guests
    before 1.0.0 read nothing there.
  - **`Rate`** (0xA7, app → game computer, sealed, twice a second where the game computer says
    `kGcFeatureRate` or `kGcFeatureParity`): `u32` kbit/s (0: leave it), `u16` loss before repairs
    per thousand (`FrameAssembler::LossPermille`), `u16` round trip in ms; later versions may add to
    the end. The kbit/s count only with `kGcFeatureRate` on both sides (1000 to 100000, passed to
    `on_rate` when they change); the loss chooses the parity (`VideoParityGroupFor`).
  - **`Parity`** (0xB5, game computer → app, with `kGcFeatureParity` on both sides): co-play's
    `VideoParity` payload (`BuildVideoParity`: the frame's fragment header with the group as
    `frag_index`, `u16` groups, the XOR of the group's fragments), after each picture's fragments.
  - **`Stats`** (0xB8, game computer → app, with `kGcFeatureStats` on both sides, once a second with
    the status): `u32` encoder kbit/s, `u32` kbit/s that went out (picture, parity, repairs), `u16`
    pictures a second, `u32` encode time in µs, `u32` pictures and `u32` fragments resent since the
    start, `u8` parity group; later versions may add to the end. The app's `LinkStats()` adds what
    it measures itself.
  - `GcRateControl` decides the rate on the app; `GameComputerClient::SetMaxKbps()` caps it while
    guests are there. Tests: `coplay-tests gc_rate`, `gc_session_comes_back`, `gc_session_ends_when`,
    `gc_new_app`, `gc_session_parity`, `gc_session_rate`; the encoder: `pcsource-retarget-test`; the
    wake settings: `hostwake-test`.
- The controllers only (1.0.0, `kGcFeaturePadsOnly`, bit 15): the app's Hello has the bit and asks
  for the smallest picture of the whole screen (`GcAskPadsOnly()`: 360 lines, 15 frames a second,
  1 Mbit/s), so that a game computer without the bit, which reads the Hello only up to
  `take_over`, starts that picture as before and the app throws it away. A game computer of 1.0.0
  says the bit in every status and, when the Hello has it too (`GcPadsOnly()`), plugs in the
  controllers and accepts at once: no capture, encoder, sound, microphone or screen sharing, its
  screen not matched; the Welcome says a picture of 0 x 0 and no sound (`AudioHeader::valid`
  false). The status (every second, with the motors), `PadFeedback`, `Power`, `Launch`, `Ping` and
  coming back after a drop are as always; it sends no `Stats` and leaves `KeyframeRequest` and
  `Rate` aside, which the app does not send then. `controltogether-pad` always asks for it, the
  app with **I play on the TV** and no room. Tests: `coplay-tests gc_pads_only`, `pad-gc-tests
  /pad-gc/pads_only`.
- Controllers' kinds (1.0.0, `kGcFeaturePadPlayStation`): after the `Pads` packet's PadStates,
  `u8 count` and a `GcPadKind` per player (0 Xbox 360, 1 DualSense, 2 DualShock 4), only to a game
  computer with the bit; it reads them only from an app whose Hello has it, and tells
  `on_pad_kinds` when they change. `PadFeedback` (0xB6, `kGcFeaturePadFeedback`): `u32` sequence,
  `u8` count, then per player its index, the kind plugged in there, which parts the game set
  (`GcPadFeedbackPart`), the light bar's RGB, the five player lights, and both triggers' mode and
  ten parameters as a DualSense's output report has them; when something changes and every second.
  The motors stay in `GcStatus`. A PlayStation controller that became an Xbox one: why, in
  `GcStatus::pads_problem` with controllers (apps before read it only without). The reports
  themselves: `coplay/include/coplay/gamecomputer_pads.h` (tests `gc_dualsense_*`,
  `gc_dualshock4_report`); the devices: `gui/src/virtualpads.cpp` (`UhidDualSense`, ViGEm's
  `vigem_target_ds4_update_ex`).
- Power (0xA8, `kGcFeaturePower`) and Launch (0xA9, `kGcFeatureLaunch`): app → game computer
  `u32` request, `u8` action (`GcPowerAction`) or op (`GcLaunchOp`, then `u32` Steam app id), sent
  three times and done once; answered with the same type (`u32` request, `u8` what, `u8` done,
  `Str16` why; the list of games in pieces of `u16` total, `u16` first, `u8` count, `u32` id and
  `Str8` name each). The game computer takes them only from an app whose Hello says it can; the app
  sends them only to one whose status says it can. Done, the session ends with
  `GcByeReason::Power` (5). Steam's files: `coplay/include/coplay/gamecomputer_steam.h`.
- The picture's codec (1.0.0): the app's `kGcFeatureHevc`, `kGcFeatureAv1` and `kGcFeatureHdr`
  say what it decodes and wants, the game computer's what it encodes; `ChooseGcCodec()` picks
  (HEVC before AV1, HDR only where both can and its screen shows HDR), and the `GcWelcome`'s codec
  byte says it with `VideoCodec`'s values (0 H.264, 1 H.265, 2 H.265 HDR, 3 AV1, 4 AV1 HDR; apps
  before it read 1 as H.265 and anything else as H.264, and never get more than H.264).
  `AcceptSession()` refuses a codec the app did not ask for. AV1 comes as OBUs with their sizes,
  a key frame with the sequence header in front (`ClassifyFrame()`). `HdrMeta` (0xB7, 28 bytes):
  u16 x and y of red, green, blue and the white point (0.00002), u32 the mastering display's most
  and least light (0.0001 cd/m²), u16 MaxCLL and MaxFALL; before each key frame of an HDR
  picture. `Mic` (0xAA): u32 sequence and one Opus frame (48 kHz, one channel, 20 ms), only
  where the Hello and the status both have `kGcFeatureMic`; late ones are left out.
  `kGcFeatureDisplayMatch` in the Hello asks for the screen to be matched, in the status says it
  can be now. Encoders: `PcCapture::Config::codec` and `hdr` (`gui/src/pcsource.cpp`); the
  screen: `gui/host/hostdisplay.cpp`; the microphone: `PcVirtualMic` (`gui/src/pcsource_linux.cpp`).
- Without the app: `coplay-sim gc-find`, `coplay-sim gc-pair ADDRESS`, `coplay-sim gc-play
  ADDRESS --app-id … --key … --pads 4 --press`, `coplay-sim gc-update ADDRESS --app-id … --key …`.
- controltogether-host's own AppImage: `scripts/build-host-appimage.sh` (the service's program,
  `psrpt-host`, and `psrpt-pin-overlay`, the PIN's card for Game Mode from the app's own code, with Qt Gui and the
  xcb platform), built and checked by `scripts/ci/build-linux.sh`. The install command's script
  is `scripts/install-controltogether-host.sh.in`, which `scripts/ci/host-installer.sh` fills in for each
  release; `scripts/bridge-release.sh` copies it and the AppImages under their names of before 0.9.0
  into the repository under the old name (`scripts/ci/old-name-copies.sh`). The update itself: `gui/host/hostupdate.cpp`, with the rules of the app's update in
  `gui/src/appupdate.cpp` (tests: `test/appupdate.cpp`). Trying it: `PSRPT_UPDATE_CHECK_URL`
  pointing at a server on this computer, as for the app (docs/releasing.md).
- The service: `gui/host/` (`controltogether-host`, whose CMake target and program file keep the
  name `psrpt-host`, see `gui/CMakeLists.txt`). It reuses the app's "This computer" source
  ([pc-source.md](pc-source.md)): the capture code is a library (`psrpt-pc`) that both link.
- The app's side: `gui/src/streamsession_gc.cpp` (a "This computer" session whose capture is
  far away), `gui/src/qmlbackend_gc.cpp`, the search in `gui/src/discoverymanager.cpp`.
