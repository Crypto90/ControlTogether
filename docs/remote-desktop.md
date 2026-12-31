# Remote desktop

Since 0.9.8 the host can let a friend **control the computer** whose picture the room sees: the
friend's pointer goes where it is over the picture, and their clicks, wheel and keys go there too,
as with any remote desktop program. For help with a setting, a game's launcher, a desktop that needs
a click, or a game played with the mouse on the desktop itself.

It is the friend who gets the host's whole computer for that time, so it is never on by itself.

Since 1.0.0 the host can do the same with its own mouse and keyboard on its **game computer**
(a Steam Machine, a Steam Deck, a PC in another room): [Control the game computer](#control-the-game-computer).

## What the host does

- It works when you share **this computer** (a game, a window or a screen) or a **game computer**
  of 0.9.8 or newer (once it is connected), in a **private** session. Public rooms never have it.
- Open the player's menu (click their name in the room panel) and choose **Let them control this
  computer** (**Let them control the game computer**). It is for this session only: the next
  session starts without it.
- While anybody may, a red bar at the top of your screen says so, above every window:
  **Mia can control this computer · Stop**. **Stop** takes it back from everybody at once; the
  player's menu has **Take back this computer** for one of them.
- When a friend leaves, or you take it back, whatever they held (a key, a mouse button) is let go
  of at once.
- One pointer: whoever uses it has it, and somebody else gets it once it rests for half a second.
  Your own mouse on your game computer (below) has it at once.

## Friends may control this computer

Since 1.0.0, for everybody on your friends list at once (`docs/friends.md`), without the player's
menu one by one: the room panel in the stream menu has **Friends may control this computer**
(**Friends may control the game computer**), under **Open to newcomers**, wherever remote desktop
is possible (this computer or a game computer, a private session).

- On, every guest who proves to be on your friends list gets it as from the player's menu, also
  whoever joins later. The proof is their friends identity, checked with keys (below), never their
  name in the session; somebody who calls themselves Mia gets nothing by it.
- Off at first, and for this session only, like the player's menu. Needs friends switched on on
  this computer (otherwise the row is grey and says so).
- The red bar says who, per person, as always. **Stop** takes it back from everybody and switches
  **Friends may control this computer** off.
- **Take back this computer** in a friend's menu keeps that friend without it for the rest of the
  session: the switch does not give it again. **Let them control this computer** there makes it
  your own choice for them, which stays when the switch goes off.
- Switched off, it takes it back from those it gave it to, not from players you let one by one.
  Somebody you remove from your friends list loses what the switch gave them; switching friends off
  on this computer switches it off.
- Friends in the app and in a web browser alike prove it by themselves, if they have friends
  switched on and you among their friends. Older apps and pages, and anybody without friends,
  simply never get it this way; the player's menu still works for them.

## What the friend does

- The app or the page says that the host lets you, and the stream menu gets **Control the
  computer** (in the room panel). Switch it on and close the menu.
- The pointer stays yours and stays visible; where it is over the picture is where the host's
  pointer goes. Clicks, double clicks, dragging, the wheel and every key go there, the Windows key
  and Command included, and so do the system's own shortcuts where this computer lets the app take
  them:
  - **Windows:** Alt+Tab, the Windows key, Alt+Esc, Ctrl+Esc, Alt+F4 and Alt+Space go to the host.
    Ctrl+Alt+Del and Win+L stay with your own Windows: no program can take them.
  - **macOS:** Cmd+Tab, Cmd+`, Cmd+Space and Ctrl with the arrows go to the host where the app has
    the Accessibility permission (System Settings → Privacy & Security → Accessibility); without it
    they stay your Mac's. Every other key goes to the host either way.
  - **Linux:** with X11 the keyboard is the window's while it is in front, Alt+Tab included; on
    Wayland the desktop keeps its own shortcuts.
  - **A web browser** keeps some keys for itself (Ctrl+W, Ctrl+T, Alt+Tab). In full screen,
    Chrome and Edge give them to the page (Keyboard Lock); hold Esc to leave full screen there.
- **Ctrl+O** (**⌘O** on a Mac) still opens the stream menu, which lets go of every key and button.
  **Control the computer** off gives the mouse and keys back to the game.
- It and **Mouse and keyboard** (for a game on the host's computer) are one or the other.

## Control the game computer

Since 1.0.0 the host of a **game computer** has the same as a friend, with its own mouse and
keyboard: the stream menu's room panel has **Control the game computer** where a friend has
**Control the computer**, with one line under it: *Your mouse and keyboard work on Steam Machine
over its picture. On by default on its desktop, off in Game Mode. Ctrl+O (⌘O on a Mac) opens this
menu.*

- Only for a game computer (`docs/game-computer.md`): not for a console, and not for this computer,
  where you sit already.
- On by default on a desktop (SteamOS's Desktop Mode, and a game computer without modes: Windows,
  macOS, a Linux desktop), off by default in Steam's Game Mode, where a controller plays (from
  1.0.0; before, off at first everywhere). What you switch is kept for that game computer and that
  mode alone (with the game computer's pairing, as `"desktop"` and `"desktop_game"` of its entry;
  a `"desktop": true` of before counts as the desktop's): off on its desktop leaves Game Mode as it
  is, and the other way round. When the game computer switches modes while you play, the switch
  follows (your choice for the new mode, else its default), and lets go of every key and button on
  the way. Friends never get it by default. The default and the choices: `gui/include/gcdesktop.h`
  (`gcdesktop-test`).
- While it is on and the stream window is in front, your pointer over the picture, clicks, double
  clicks, dragging, the wheel and every key go to the game computer, the system's own shortcuts
  included where this computer lets the app take them (as for a friend, above). Over the picture
  your own pointer is hidden (from 1.0.0): the other computer's is drawn in the picture, also on a
  Linux desktop, where KDE and GNOME send it beside the picture and the game computer draws it in.
  It shows again over the bars around the picture, outside the window, when the window goes to the
  background or the menu opens, and when you switch it off; and in Steam's Game Mode, where
  gamescope draws no pointer into the picture. The app sets it again at every move (QML's items
  and Windows' title bar and borders show their own). A friend's app and page do the same (a friend
  knows Game Mode only where the host lets friends switch modes). **Ctrl+O** (**⌘O**) still opens the stream menu, which lets go of every key and
  button there; another window in front does the same.
- With or without friends in the session, played alone (**Play**) or hosted, on the same network or
  over the internet, in Game Mode and on the desktop of SteamOS, and with Windows, Linux and macOS
  game computers. A Mac game computer needs the Accessibility permission for `psrpt-host`, as for a
  friend.
- **The pointer is yours first.** Friends you let control the game computer share it with you:
  your mouse takes it at once, a friend gets it once yours rests for half a second (and yours
  takes it back as soon as you move it, click or type). Switching it off, or opening the menu, frees
  it for them at once.
- **It wins over mouse and keyboard as a controller** (Settings › Keyboard & mouse, **Mouse aims**):
  while it is on, the mouse and keys work on the game computer's desktop, not as a controller; they
  play as a controller again once it is off. The row says so when mouse and keyboard play, and so
  does **Mouse aims**' tip in the dock.
- The red bar (**Mia can control this computer**) is about friends only; your own mouse needs none.
- A game computer older than 0.9.8 does not take it: the app says so once and switches it off.
  Update it from its card on the start page.

## Where the pointer lands

The friend sends where the pointer is over the picture, 0 to 65535 each way, whatever the picture's
size on their screen, fitted, zoomed or stretched: the app takes it from where its renderer draws
the picture, the page from the picture's box (`canvasPictureRect`).

The host puts it on the shared thing:

| Shared | Where the pointer goes |
| --- | --- |
| A window | over that window, as it stands on the screen now |
| A screen | over that screen |
| A game computer, Game Mode or desktop | over its whole screen (Linux: a second uinput device, an absolute pointer) |

## How it travels

- `KeyMouse` (0x17) as for games, with three more fields at the end: `1`, x and y (U16 each). Older
  hosts read the packet without them and ignore the place.
- The host takes the place only from a guest it allows (`Host::SetGuestDesktop`); for the others the
  packet is a game's mouse and keyboard, or nothing. That guest alone learns that it may: one more
  byte at the end of its session state (`SessionState::desktop`, after the players' looks).
- When a guest switches from the computer to the game or back, the host lets go of what the other
  way held, even if that one update is lost on the way.
- A game computer gets it from the host's app as `GcPacket::Desktop` (0xA6), sent twice with a
  number, and its host service puts it in. The host's own mouse and keyboard (Control the game
  computer) go the same way: the game computer does not know whose they are.
- One pointer: `coplay::DesktopPointer` (`coplay/include/coplay/desktop.h`) decides between the
  guests (their slots) and the host's own (`kDesktopHost`): whoever has it keeps it while they use
  it, a guest gets it once it rested `kDesktopRestMs` (500 ms), the host's own at once; what the one
  before held is let go of first. The app keeps one for the session (`StreamSession::RemotePointer`),
  which puts it into this computer (`PcInput`) or sends it to the game computer
  (`GameComputerClient::MoveDesktop`, which keeps the wheel's running totals, also through a let-go).
- Whether a game computer takes Desktop packets: its status carries the byte about Steam's own
  screens (`GcStatus::steam_menu`), which came with them in 0.9.8 (`GcStatus::takes_desktop`).
  Older ones get neither the host's switch nor the guests' remote desktop.
- The host's own: `StreamSession::gameComputerDesktop` (the room panel's row), its state in
  `gc_desktop_own`, from the stream window as a guest's (`QmlMainWindow::MouseCatch::Desktop`,
  `CoPlayDesktopPointer`, `CoPlayKeyMouseEvent`, `CoPlayDesktopKey`); remembered by
  `QmlBackend::rememberGameComputerDesktop`.
- **Friends may control this computer:** while it is on, the host sends each guest `FriendAsk`
  (0x2F) every two seconds until it proves who it is, and a friend answers with `FriendProof`
  (0x35). The bytes, keys and labels are in `docs/friends-protocol.md`, "Friends in a session". In
  short: the ask names the host only to who knows its friends fingerprint already, with its
  signature sealed; a guest answers only a host on its own friends list whose signature is good,
  and seals its proof (its identity keys and its signature) to the host's identity key, so that only
  the host reads who answered. Both are bound to the host's challenge for that connection and to
  the nonce of the guest's Hello: a proof is worth nothing on any other connection. The library
  (`Host::SetFriendCheck`, `HostCallbacks::on_friend_proven`, `GuestInfo::friend_fp`) checks the
  proof; the app's friends list decides whether that fingerprint is a friend
  (`StreamSession::CoPlayApplyFriendsDesktop`), and gives it through `Host::SetGuestDesktop` as the
  menu does. The app answers from `ClientConfig::friends_identity` (its friends as they were when it
  joined), the page from its friends client (`answerFriendAsk`).
- Older apps, pages and relays pass the two new packets on or ignore them: no version changed.
- The host injects it with `PcInput::ApplyDesktop` (`gui/src/pcinput.cpp`, `pcinput_mac.mm`):
  Windows' SendInput with an absolute pointer over the virtual desktop, a uinput keyboard and an
  absolute pointer on Linux, CGEvent on a Mac (Accessibility). Only Ctrl+Alt+Del is held back.

## Limits

- **Windows:** programs that run as administrator (the Task Manager, an installer's prompt) and
  Windows' own security screens do not take input from a program that does not; run the app as
  administrator for those.
- **macOS:** the host's app needs the Accessibility permission; asked for when you let somebody.
- **Linux:** the host needs `/dev/uinput`, as for the friends' controllers (**Set up controllers** on the Host page does it).
- **A game computer** has the same limits itself, for friends and for Control the game computer
  alike: `psrpt-host` needs the Accessibility permission on a Mac and `/dev/uinput` on Linux
  (`controltogether-host controllers`); on Windows, windows that run as administrator stay out of
  reach. Where it cannot put the input in, its log says so (`Remote desktop cannot control this
  computer`); the app does not hear of it.
- Two friends at once: one pointer, keys from both count together, as with games.
- **Friends may control this computer** rests on the session's keys, which all come from the
  invite. Somebody who has the invite and sits on the way between you and a friend (or gets a
  friend to join through them) could pass a live ask and the friend's answer on, and be taken for
  that friend for this session: the proof is bound to the challenge and the Hello, which whoever is in
  between passes on, and not to the connection's keys. For that both sides would have to put something
  of their own into those keys, which today's sessions do not do. They could not reuse a proof later or elsewhere, make one without
  the friend's key, or read who the friend is. The red bar shows who has it, under the name the
  room sees, and the app's log adds the name on your friends list.
- A guest in the app answers with the friends it had when it joined (the page with its friends at
  every ask): a friend made during the session in the app proves it after joining again.

## Tested

The protocol, the permission and the switch-over in the library tests
(`net_remote_desktop_only_for_the_guest_allowed`, `gc_session_remote_desktop`), the page's part in
`test/web/desktop.test.mjs`. The page against `coplay-sim host … --desktop` (which gives every guest
the computer and prints what arrives, putting nothing in) in Chrome on one machine: the switch, the
pointer's place over a fitted picture (the middle is 32768,32768, outside the picture it stays at
the edge), clicks, the wheel, held Shift and Command, ⌘O letting go, and switching off letting go.
**Not tried yet on real computers:** the injection on Windows, Linux and macOS, the system
shortcuts on each, and the app as the friend.

**Control the game computer:** in the library tests `desktop_pointer_host_at_once_guests_after_a_rest`
(who has the pointer, the host at once, guests after a rest, letting go) and
`gc_session_host_controls_its_game_computer` (the host's own updates reach a game computer as
Desktop packets over a guest's, the guest's dropped meanwhile, switching off lets go, no wheel step
out of nowhere afterwards), and `gc_status_says_when_it_switches_modes_older_ones_do_not` (an older
game computer does not take it). The room panel's row rendered with `scripts/appshot`. **Not tried
yet:** a real game computer (a Steam Machine in Game Mode and Desktop Mode, Windows and macOS game
computers), the app with it, and the system shortcuts from the host's side.

**Friends may control this computer:** the ask and the proof in the library tests
(`friends_session_ask_and_proof`: forged asks, other connections, other hosts, changed bytes;
`net_friends_get_the_computer_others_never`: a friend gets it, somebody who has the host as a friend
without being the host's does not, a guest who is no friend and an older app never answer;
`net_friend_proof_of_another_connection_counts_for_nothing`, `net_friend_proves_itself_through_the_relay`),
the app's and the page's bytes against each other (`friend_check` in `test/web/friends-vectors.json`,
`test/web/friends.test.mjs`), the page's answering in `test/web/desktop.test.mjs`, both friends clients against the real friends
server (`test/friends-client.sh`: what the app hands a session of its friends;
`test/web/friends-client.test.mjs`: the page answers a friend who hosts, nobody else, and no one
once unfriended). The room panel's
row rendered with `scripts/appshot`. **Not tried yet:** two real apps or an app and a page that are
friends, in a real session.
