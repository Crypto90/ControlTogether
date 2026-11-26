# A game computer

A **game computer** is a computer that you play on from another one, as if it were a
PlayStation: a Steam Deck, a Steam Machine, a gaming PC, a mini PC, a laptop, a Mac. It runs
`psrpt-host`, a small program without a window that comes with the app. The app on your
other computer finds it on your network, pairs with it once with a PIN, and plays on it:
you see and hear its screen, and your controller is its player 1.

Friends join that session exactly as they join a PlayStation session, in the app or in a
browser, and with **Each their own controller** they are players 2, 3 and 4 there. Whatever
runs on the game computer comes along: Steam and Steam Big Picture, PC games, emulators,
the Xbox app with Remote Play or cloud gaming.

```
 the game computer                  your computer                      your friends
 (Steam Deck, PC, Mac)              (the app)                          (app or browser)
 psrpt-host ── picture, sound ──▶   you see and hear it   ── as from a console ──▶
            ◀── controllers 1–4 ──  your controller + theirs ◀── their controllers ──
```

Everything stays between your computers: the game computer talks only to the app that
plays on it, on your own network (or on an address you give it). Nothing of it passes
through gamernova.net. Like the rest of the project it is open source (AGPLv3) and free.

## What it needs

| System | Picture and sound | Controllers for the players |
| :--- | :--- | :--- |
| **Steam Deck / SteamOS** (Game Mode and Desktop Mode) | Game Mode: the game screen straight from gamescope, without asking. Desktop Mode: the system's screen sharing asks once which screen, then remembers. | Xbox controllers through the kernel's uinput: SteamOS allows it for the user at the Deck. |
| **Linux** with PipeWire | The system's screen sharing (xdg-desktop-portal) asks once on that computer's screen, then remembers. | uinput; `psrpt-host status` shows the one command that allows it, if it is not allowed yet. |
| **Windows 10 2004+ / 11** | Windows Graphics Capture, the graphics card's encoder. | The free [ViGEmBus](https://github.com/nefarius/ViGEmBus/releases/latest) driver, installed once. |
| **macOS 13+** | ScreenCaptureKit: allow `psrpt-host` once under **Privacy & Security → Screen & System Audio Recording**. | None: macOS lets programs add game controllers only with a permission Apple gives out itself. On a Mac game computer everybody watches; somebody at the Mac can play with its own controller or keyboard. |

The app on your other computer is the normal PSRemotePlayTogether, version 0.8.0 or newer,
on Windows, Linux or macOS.

## Setting it up

`psrpt-host` is in every download of the app: next to `PSRemotePlayTogether.exe` on Windows,
inside the Mac app, and inside the Linux AppImage. `psrpt-host install` makes it start with
your login from now on, and starts it now.

**Steam Deck / SteamOS** (in Desktop Mode, once):

1. Download the AppImage from the [releases](https://github.com/Crypto90/PSRemotePlayTogether/releases/latest) into `~/Applications`.
2. Open **Konsole** and run (with the file name you downloaded):
   ```bash
   chmod +x ~/Applications/PSRemotePlayTogether-*.AppImage
   ~/Applications/PSRemotePlayTogether-*.AppImage psrpt-host install
   ```
3. Go back to Game Mode: it keeps running there. Pair your app whenever you like (see
   [Pairing](#pairing)): in Game Mode the PIN shows over the game, in Desktop Mode as a
   notification.

**Linux:** the same with the AppImage. It installs a systemd user unit
(`~/.config/systemd/user/psrpt-host.service`); its log is `journalctl --user -u psrpt-host`.

**Windows:** install the app (or unzip it), then in a Command Prompt:

```bat
"%LOCALAPPDATA%\Programs\PSRemotePlayTogether\psrpt-host.exe" install
```

(Or, with the zip, `psrpt-host.exe install` in the app's folder.) It starts with your Windows
login from now on, as an entry under `HKCU\Software\Microsoft\Windows\CurrentVersion\Run`.
When Windows' firewall asks, allow it on **private networks**. Install
[ViGEmBus](https://github.com/nefarius/ViGEmBus/releases/latest) once so that the players'
controllers reach the games. Updates of the app stop it and start it again by themselves.

**macOS:** in Terminal:

```bash
/Applications/PSRemotePlayTogether.app/Contents/MacOS/psrpt-host install
```

It installs a LaunchAgent (`~/Library/LaunchAgents/net.gamernova.psrpt-host.plist`); its log
is `~/Library/Logs/psrpt-host.log`. The first time something is shared, macOS asks for the
Screen Recording permission for `psrpt-host`.

`psrpt-host install --print` only shows what it would write, and where, without installing
anything. After the app was updated, `psrpt-host install` once more starts the new version
(Windows does this by itself).

## Pairing

The game computer shows up on the app's start page next to your consoles, with a drawing of
its kind and **Not paired yet**. Choose **Pair**:

- On its screen, a notification shows an **8-digit PIN** (Linux and SteamOS desktops,
  Windows, macOS).
- On a **Steam Deck in Game Mode** (and SteamOS on other computers), which shows no
  notifications, the PIN appears in a card over the game instead, drawn by gamescope above
  everything the way MangoHud's overlay is. It goes away once the PIN is used or after
  5 minutes, and it takes no buttons from the game.
- No screen to look at (a computer without a desktop, over SSH)? Run `psrpt-host pair` on
  it: it shows the same PIN and waits until it is used.

Type the PIN in the app. That is all, once per app. The PIN works for 5 minutes and for 5
tries; a new one: **Show a new PIN**, or `psrpt-host pair` again.

The PIN never travels over the network. Both sides prove that they know it with a password
key exchange (CPace on X25519), and from it each keeps a key of its own for that app: whoever
listens learns nothing, and one wrong try is all an attacker gets per PIN try. Only paired
apps can ever connect.

`psrpt-host apps` lists the paired apps; `psrpt-host apps remove 2` (its number, or its name)
removes one, and an app that plays at that moment stops at once. The app's card has
**Forget** in its menu, for the other direction.

## Playing

On the start page, **Play** on the game computer's card plays on it alone, like **Play** on a
console. On the **Host…** page it stands among the consoles: choose it, and friends join as
they join a console. **Who controls** has **Each their own controller** for it, as for a game
on this computer: you are player 1, your friends 2, 3 and 4.

**What it shares:** its whole screen, as a console does (on a Steam Deck in Game Mode: the
game screen). Or one of its windows or screens: **What it shares…** in the card's menu, or
on the Host page under the chosen game computer, lists what it has. A chosen window has to be
open when you start.

The picture is as high as **Picture** says for "This computer" on the Host page (its width
follows the shape of what is shared), at the bit rate set there or the game computer's own
choice. The game computer's sound is yours as well as your friends'.

One app plays on a game computer at a time. While it is busy its card says who plays.

While an app plays on it, the game computer stays awake and keeps its screen on (a logind
inhibitor on Linux and SteamOS, an assertion on a Mac, Windows' own setting), even when nobody
touches it; afterwards it sleeps as it is set to.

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

- The game computer listens on **UDP 9413** (`psrpt-host set port PORT` for another). The
  app finds it by asking the network's broadcast address, the way it finds a PS5.
- On another network (a second router, a VPN, a friend's house): **Add console** on the
  start page, its address, and **A game computer**. It shows up as soon as it answers there.
  Over the internet, forward UDP 9413 on its router to it, or better use a VPN between the two.
- Your friends never talk to the game computer: they talk to your app, as with a console.
  Your upload carries the game to them, the game computer's upload only to you.

## Commands

| Command | What it does |
| :--- | :--- |
| `psrpt-host install` | starts it with your login from now on, and now (`--print`: only show what it would write) |
| `psrpt-host uninstall` | stops it and takes it out again; the paired apps stay for next time |
| `psrpt-host stop` | stops the running one; it starts again with the next login |
| `psrpt-host pair` | shows the PIN for pairing (opening one if none is up) and waits until it is used |
| `psrpt-host apps` / `apps remove WHICH` | lists the paired apps / removes one |
| `psrpt-host status` | whether it runs, how it is set, whether picture and controllers are possible |
| `psrpt-host set name NAME` | the name the apps show (nothing: the computer's own) |
| `psrpt-host set kind KIND` | its drawing: `steamdeck`, `steammachine`, `tower`, `minipc`, `laptop`, `macmini`, `macbook` (nothing: found by itself) |
| `psrpt-host set port PORT` | the UDP port |
| `psrpt-host targets` | the windows and screens it can share |
| `psrpt-host run [--verbose]` | the service itself in this window (what install starts); `--verbose` logs what each player presses |

From the AppImage, every command is `PSRemotePlayTogether-….AppImage psrpt-host COMMAND`.

Its settings and the paired apps are in `~/.config/psrpt-host` (Linux), `~/Library/Application
Support/psrpt-host` (macOS) or `%APPDATA%\psrpt-host` (Windows), readable only by you.

## Removing it

```bash
psrpt-host uninstall
```

(from the AppImage: `….AppImage psrpt-host uninstall`; on Windows `psrpt-host.exe uninstall`.)
It stops, and no longer starts with your login. Uninstalling the app on Windows does the same.
To forget the paired apps too, delete its settings folder (above).

## When something does not work

- **The app does not find it:** `psrpt-host status` on it says whether it runs. A firewall
  has to let UDP 9413 in (Windows asks on the first start; on Linux e.g. `sudo ufw allow
  9413/udp`). On a Mac the app needs **Local Network** under Privacy & Security, as for consoles.
  Or add it by its address.
- **Black picture:** a game in exclusive fullscreen or protected video can stay black on
  Windows (use borderless or windowed). On a Mac, allow Screen Recording for `psrpt-host`. On
  Linux desktop, somebody has to answer the system's question on its screen once.
- **Friends cannot play:** `psrpt-host status` says why (no ViGEmBus on Windows, no uinput
  access on Linux, a Mac). The app says it too when the session starts.
- **You are player 2:** see [Player order](#player-order-on-a-steam-deck-and-with-a-controller-at-the-game-computer).
- **Some anti-cheat systems** refuse virtual controllers.

## What has been tried, and what not yet

Tried on a Mac (2026-11-25) with `psrpt-host` on the same Mac and its moving test picture
(`PSRPT_PC_SOURCE_TEST=1`): the app found it by itself, a wrong PIN was refused, the right
one paired (`psrpt-host pair` showed the same PIN and saw the pairing), **Play** showed its
picture, the app's own controller arrived as player 1; hosted with **Each their own
controller**, a guest joined, got its picture and sound and pressed as player 2; with the
command-line client all four players arrived. An app that goes quiet ends its session there.
The protocol (finding, pairing, the session, loss of packets, taking over, removing an app)
is covered by the library's tests on every system the CI builds.

Not tried yet: a real **Steam Deck** (Game Mode's gamescope picture, Desktop Mode's screen
sharing, uinput there, the player order, whether Game Mode's own sleep respects the inhibitor,
the PIN over Game Mode: its window and its mark were checked on an X server, not under gamescope), **SteamOS** on a Steam Machine, a real **Windows** PC (capture,
ViGEmBus, the Run entry, the firewall question, the installer and update stopping it), a
Linux desktop's systemd unit and notifications, real games, and two different computers on a
real network. Please report how it goes.

## For developers

- The protocol: [`coplay/include/coplay/gamecomputer.h`](../coplay/include/coplay/gamecomputer.h)
  (discovery text on UDP like a PS5's, CPace pairing, a Hello sealed with a key from the pair
  key, then co-play's video fragments with Nack and key frame requests, Opus sound, up to four
  controllers, the motors and the game in a status every second). Tests: `coplay-tests gc_`.
- Without the app: `coplay-sim gc-find`, `coplay-sim gc-pair ADDRESS`, `coplay-sim gc-play
  ADDRESS --app-id … --key … --pads 4 --press`.
- The service: `gui/host/` (`psrpt-host`). It reuses the app's "This computer" source
  ([pc-source.md](pc-source.md)): the capture code is a library (`psrpt-pc`) that both link.
- The app's side: `gui/src/streamsession_gc.cpp` (a "This computer" session whose capture is
  far away), `gui/src/qmlbackend_gc.cpp`, the search in `gui/src/discoverymanager.cpp`.
