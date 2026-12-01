# Remote desktop

Since 0.9.8 the host can let a friend **control the computer** whose picture the room sees: the
friend's pointer goes where it is over the picture, and their clicks, wheel and keys go there too,
as with any remote desktop program. For help with a setting, a game's launcher, a desktop that needs
a click, or a game played with the mouse on the desktop itself.

It is the friend who gets the host's whole computer for that time, so it is never on by itself.

## What the host does

- It works when you share **this computer** (a game, a window or a screen) or a **game computer**,
  in a **private** session. Public rooms never have it.
- Open the player's menu (click their name in the room panel) and choose **Let them control this
  computer** (**Let them control the game computer**). It is for this session only: the next
  session starts without it.
- While anybody may, a red bar at the top of your screen says so, above every window:
  **Mia can control this computer · Stop**. **Stop** takes it back from everybody at once; the
  player's menu has **Take back this computer** for one of them.
- When a friend leaves, or you take it back, whatever they held (a key, a mouse button) is let go
  of at once.
- One pointer: whoever uses it has it, and somebody else gets it once it rests for half a second.

## Friends may control this computer

Since 0.9.10, for everybody on your friends list at once (`docs/friends.md`), without the player's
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
  number, and its host service puts it in.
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
- Two friends at once: one pointer, keys from both count together, as with games.
- **Friends may control this computer** rests on the session's keys, which all come from the
  invite. Somebody who has the invite and sits on the way between you and a friend (or gets a
  friend to join through them) could pass a live ask and the friend's answer on, and be taken for
  that friend for this session; the proof cannot be bound to the connection itself without changing
  how sessions make their keys. They could not reuse a proof later or elsewhere, make one without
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
