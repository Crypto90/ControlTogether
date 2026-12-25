# controltogether-pad: a console or game computer with the controller only, for CryptoPad

`controltogether-pad` connects to a PS5 or PS4 over Remote Play, or to a ControlTogether
**game computer** (a Steam Deck, Steam Machine, gaming PC or Mac that runs
`controltogether-host`, [game-computer.md](game-computer.md)), with the controller
only, as ControlTogether's "I play on the TV": no picture and no sound are shown on the
computer. It is made for [CryptoPad](https://github.com/Crypto90/CryptoPad), the
controller overlay for OBS: CryptoPad reads a controller that is connected to the
computer, draws it in its overlay, and passes it through to the console or game computer
with this program. Rumble and the DualSense's trigger effects come back the same way.

It is a small program of its own, without a window: CryptoPad starts it and talks
to it through its stdin and stdout, one JSON object per line. Nobody starts it by
hand, though a person can, to try it.

- Same network only (or any address the computer can reach, such as through a
  VPN): no Remote Play over the internet through PSN.
- The PSN account id that registration needs is found by CryptoPad (sign-in to
  PSN in Python, as `scripts/psn-account-id.py` does), not by this program.
- One controller per session, as one controller of the console, or player 1 of the
  game computer.

## Licence and source

`controltogether-pad` is part of ControlTogether and under the same licence: the
GNU AGPL 3.0 with the additional permission for OpenSSL
([LICENSES/AGPL-3.0-only-OpenSSL.txt](../LICENSES/AGPL-3.0-only-OpenSSL.txt)). Its
source is `pad/`, the library in `lib/` and the game computer's protocol in
`coplay/` of <https://github.com/Crypto90/ControlTogether>. It is a separate program that
CryptoPad (MIT) starts and talks to over stdin and stdout; CryptoPad does not link
it. Whoever ships it passes it on with its zip's `LICENSE.txt`, `THIRD-PARTY.txt`
and `README.txt` (which names the exact source it was built from).

## Getting it

Every build of ControlTogether makes one zip per system, and every release carries
them under the same names (so `releases/latest/download/<name>` always works):

| File | System | Inside |
| --- | --- | --- |
| `controltogether-pad-windows.zip` | Windows 10 / 11, 64-bit | `controltogether-pad.exe` |
| `controltogether-pad-macos.zip` | macOS 15 or newer, Apple silicon | `controltogether-pad` |
| `controltogether-pad-linux.zip` | Linux x86_64, any distribution | `controltogether-pad` (static) |

Each zip also has `README.txt`, `LICENSE.txt` and `THIRD-PARTY.txt`, and a
`.sha256` next to it. **Nothing else has to be shipped beside the program**: OpenSSL
and the C++ runtime are linked in, and it needs only what comes with the system (on
Windows `kernel32`, `ws2_32`, `bcrypt`, `crypt32`, `iphlpapi`, `advapi32`, `user32` and
the C runtime of Windows 10 and 11; on macOS `libSystem`, `libc++` and `CoreServices`; on
Linux nothing at all). The macOS one is signed ad hoc, which is enough to run it; an app
that is signed and notarized signs it again with its own identity when it packs it.
Downloaded on its own, macOS quarantines it like any download
(`xattr -d com.apple.quarantine controltogether-pad`).

Between releases, a build's zips are artifacts of the
[Build workflow](https://github.com/Crypto90/ControlTogether/actions/workflows/build.yml)
named `controltogether-pad-windows`, `-macos` and `-linux`
(`gh run download <run> -R Crypto90/ControlTogether -n controltogether-pad-windows`).

## The interface

### Rules for every command

- **stdout** carries only JSON objects, one per line (UTF-8, `\n` at the end; also on
  Windows). Every line has `"event"`. Lines and members may be added in later
  versions: ignore what you do not know.
- **stderr** is a log for people (`[I] ...`, `[E] ...`). Show it in a log file, never
  parse it. `--verbose` makes it much longer, with protocol data that should not be
  shared.
- **Secrets are never on the command line**, where other programs on the computer
  can read them. Registration keys, pair keys and PINs come on **stdin**, as a JSON
  object on one line (the first line, or for `pair` the line after `pin_shown`). No
  line on stdout or stderr repeats them, except `registered` and `paired`, whose job
  it is.
- **Every failure** is one line
  `{"event":"error","code":"<short_snake_code>","message":"<plain English>"}`
  (sometimes with `"detail"`, the library's own last words, for a log) and an exit
  code that is not 0.
- `controltogether-pad --version` prints
  `{"event":"version","version":"0.9.9","protocol":1,"openssl":"OpenSSL ...","targets":["ps5","ps4","gc"]}`.
  `protocol` goes up only when something changes that an older CryptoPad would get
  wrong; check that it is `1`. `targets` lists what `--target` takes (`gc`: a game
  computer); a build without it knows only consoles.

| Exit code | Meaning |
| --- | --- |
| 0 | Done (for `play`: stopped, or the console went to rest mode) |
| 1 | It did not work; the last line is an `error` |
| 2 | The command line or the first line on stdin was wrong (`bad_arguments`, `bad_input`) |

| Error code | When |
| --- | --- |
| `bad_arguments` | the command line is wrong |
| `bad_input` | the first line on stdin is missing, is not JSON, or lacks a key |
| `bad_host` | `--host` cannot be resolved |
| `network` | no socket, or nothing could be sent (no network; on macOS, no access to the local network) |
| `register_failed` | the console did not register this computer |
| `wake_failed` | the wake-up packet could not be sent |
| `no_answer` | no game computer answers at `--host` (and `--port`) |
| `app_only`, `wrong_pin`, `pin_expired`, `too_many_tries`, `cancelled` | `pair` with a game computer did not pair (see `pair`) |
| `internal` | something that should not happen |
| a quit reason (see `play`) | a session that ended by itself with an error |

### Which command for which

| | PS5 / PS4 | Game computer |
| --- | --- | --- |
| `discover` | `console` lines | `game_computer` lines, in the same run |
| once, to be let in | `register --target ps5\|ps4`, PIN and PSN account id on stdin | `pair`, its PIN on stdin |
| `wake` | `--target ps5\|ps4`, `regist_key` on stdin | `--target gc --mac …`, nothing on stdin |
| `play` | `--target ps5\|ps4`, `regist_key` and `rp_key` on stdin | `--target gc`, `app_id` and `pair_key` on stdin |
| `--port` | (fixed ports) | `discover`, `pair`, `play`: its port, when it was set to another than 9413 |
| `--dualsense` | PS5: trigger effects and haptics | no effect (a game computer plugs in an Xbox 360 controller) |
| `--retry-seconds` | `play` | `play` |
| controller lines on stdin | all of them | the same lines; the touchpad's fingers are left out there |
| back on stdout | rumble, haptics, triggers, led, … | rumble |

### `discover`: which consoles and game computers are there

```
controltogether-pad discover [--host IP] [--port 9413] [--timeout-ms 2000]
```

Asks every console and game computer in the network (or only the one at `--host`) and
prints one line for each that answers, as they answer, then `done`. Nothing that
answers is not an error. On a Mac, when nothing at all answered, a warning comes before
`done`:

```
{"event":"warning","code":"local_network","message":"Nothing answered. On a Mac, allow CryptoPad under System Settings › Privacy & Security › Local Network, then search again."}
```

macOS keeps the answers of the local network from a program whose app the user has not
allowed there, without an error: sending works, nothing comes back. Show the message, or
point the user at that switch (see [Systems](#systems)). Other systems never print it.

```
{"event":"console","host":"192.168.1.20","name":"PS5-123","target":"ps5","state":"ready","id":"A1B2C3D4E5F6","system_version":"...","app_name":"...","app_id":"..."}
{"event":"game_computer","host":"192.168.1.30","port":9413,"name":"steamdeck","kind":"steamdeck","system":"linux","id":"00112233445566778899aabbccddeeff","version":"0.9.9","state":"ready","wake":["aa:bb:cc:dd:ee:ff"]}
{"event":"done"}
```

For a console, `state` is `ready` (on), `standby` (rest mode) or `unknown`.
`system_version`, `app_name` and `app_id` (the game that runs) are there only when the
console says them.

For a game computer:

| Key | Meaning |
| --- | --- |
| `host`, `port` | where it answered: what `pair` and `play` take as `--host` and `--port` |
| `name` | its name, as its owner set it (`controltogether-host set name`) or the computer's own |
| `kind` | what it is, for a picture: `steamdeck`, `steammachine`, `tower`, `minipc`, `laptop`, `macmini`, `macbook`, `imac`, `macstudio` or `pc` (unknown) |
| `system` | `linux`, `windows` or `macos` |
| `id` | its id, 32 hex digits: the same at every address, kept with its pairing |
| `version` | the version of ControlTogether it runs |
| `state` | `ready`; `busy` while an app plays on it (`busy_with` names that app); `app_only`, see below |
| `game` | the game it runs, when it knows one |
| `wake` | its network adapters that wake it from sleep, for `wake --target gc` (`[]`: none, or it does not say; Windows and Mac game computers do not yet) |

`app_only` is a computer where the ControlTogether app is open but no
`controltogether-host` runs: it answers so that CryptoPad can say where the app is
open and that it has to be set up as a game computer first
([game-computer.md](game-computer.md)); it cannot be paired or played on. Lines with
`state` values that are not known yet should be shown as not playable.

With `--host` it ends as soon as a console or a game computer answered there. It asks
again every half second until `--timeout-ms`. Game computers are asked on UDP 9413
(`--port` for one that was set to another, `controltogether-host set port`), at the
network's broadcast address and each of this computer's networks' own, as the app
does.

### `register`: once per console

```
controltogether-pad register --host IP --target ps5|ps4
stdin: {"pin":"12345678","account_id":"<base64 of the 8-byte PSN account id>"}
```

On the console: **Settings → System → Remote Play → Link Device** (PS5) or
**Settings → Remote Play Connection Settings → Add Device** (PS4) shows an 8-digit
PIN; keep that screen open while this runs. `pin` may also be a number.
`account_id` is the PSN account id of the account signed in on the console, as the
8 bytes of the number, little endian, in base64 (the URL alphabet and missing `=`
are fine too). From the number PSN gives, in Python:
`base64.b64encode(int(account_id).to_bytes(8, "little")).decode()`.
`--target ps4` means a PS4 with system software 8.0 or newer (every PS4 since 2020).

```
{"event":"registered","host":"192.168.1.20","target":"ps5","nickname":"PS5-123","server_mac":"a1b2c3d4e5f6","regist_key":"<32 hex digits>","rp_key":"<32 hex digits>","rp_key_type":2}
```

Keep all of it, like a password: `regist_key` and `rp_key` let anyone in the
network play on the console. `regist_key` is the 16 bytes of the registration key
(the key's text, then zeros), `rp_key` the 16 bytes of the Remote Play key,
`server_mac` the console's 6 bytes. Registration ends within a minute;
`register_failed` usually means the PIN was wrong or no longer shown, or the account
id is not that of the account on the console (`detail` says what the library saw).

### `pair`: once per game computer

```
controltogether-pad pair --host IP [--port 9413] [--app-id <32 hex digits>]
stdin, once pin_shown is printed: {"pin":"12345678"}
```

Asks the game computer to show a PIN, as the app's **Pair** does. Its screen shows an
8-digit PIN (a notification on a desktop, a card over the game in a Steam Deck's Game
Mode); then this prints

```
{"event":"pin_shown","name":"steamdeck","on_screen":true,"seconds":300}
```

and waits for the PIN on stdin. `on_screen` false: the game computer has no screen
to show it on (a computer without a desktop); `controltogether-host pair` in a terminal
there shows it. `seconds` is how long the PIN still works (5 minutes from when it came
up). `pin` may have spaces in it as typed (`"1234 5678"`), or be a number (leading
zeros are put back). The PIN never travels: both sides prove that they know it
(CPace), and from it they make a key of their own for this computer.

```
{"event":"paired","host":"192.168.1.30","port":9413,"id":"00112233445566778899aabbccddeeff","name":"steamdeck","kind":"steamdeck","app_id":"<32 hex digits>","pair_key":"<64 hex digits>"}
```

Keep `id`, `app_id` and `pair_key` (and `host`, `port`, `name` to show it), the pair
key like a password: with it, anyone in the network can play there. The game computer
lists this computer among its paired apps as "CryptoPad on *this computer's name*"
(`controltogether-host apps`, where its owner can also remove it).

`app_id` is who this computer is to the game computer. Without `--app-id` every
pairing makes a new one; CryptoPad should keep the first one it gets and pass it as
`--app-id` to every later `pair` (with any game computer), so that pairing again
replaces its entry there instead of adding a second one.

| Error code | Meaning |
| --- | --- |
| `no_answer` | no game computer answers at that address (and port), or it stopped answering. On a Mac, when nothing answered at all, the `local_network` warning (as for `discover`, ending "then try again.") comes before it |
| `app_only` | the ControlTogether app is open there, but no `controltogether-host` runs: nothing to pair with |
| `wrong_pin` | not the PIN it shows; run `pair` again (the same PIN stays up, with a few tries) |
| `pin_expired` | it has no PIN up any more: 5 minutes passed, or the PIN was used; `pair` again shows a new one |
| `too_many_tries` | the PIN was typed wrong too often; `pair` again shows a new one, after a wait that gets longer each time (the message says how long; at the game computer itself `controltogether-host pair` shows one at once) |
| `cancelled` | `{"cmd":"stop"}` or the end of stdin came instead of the PIN (exit 1, nothing paired) |
| `bad_input` | the line was not a PIN of 8 digits (exit 2) |

### `wake`: out of rest mode, or out of sleep

```
controltogether-pad wake --host IP --target ps5|ps4
stdin: {"regist_key":"<32 hex digits, as registered>"}
```

Sends the wake-up packet and prints `{"event":"woken"}`. That only says it was
sent: the console takes 10 to 30 seconds. Ask `discover --host IP` until `state` is
`ready`, or start `play` right away, which tries again for `--retry-seconds`.

```
controltogether-pad wake --host IP --target gc --mac aa:bb:cc:dd:ee:ff [--mac …]
```

A game computer that sleeps: the Wake-on-LAN magic packet for each adapter that
`discover` listed under `wake` (keep that list with the pairing: a sleeping computer
answers nothing), to UDP port 9 of the network's broadcast address, each of this
computer's networks' own and `--host`, as the app's **Wake up & play** does. Nothing
secret, nothing on stdin. It prints `{"event":"woken","packets":N}`, N the packets
sent. A computer wakes like this from sleep, not when it is switched off, and only
where it was set up for it (`controltogether-host wake on` there); give `play` a
minute and a half (`--retry-seconds 90`): a computer that sleeps deeply takes its
time, and its network comes last.

### `play`: the session

```
controltogether-pad play --host IP --target ps5|ps4 [--dualsense] [--retry-seconds 20]
stdin: {"regist_key":"...","rp_key":"...","server_mac":"...","rp_key_type":2}
       then one controller state per line, as often as the controller is read
```

`regist_key` and `rp_key` are needed; `server_mac` and `rp_key_type` (what
`register` printed besides) may be sent and are checked, but are not needed in the
same network. `--dualsense` tells a PS5 that the controller is a DualSense: games
then send adaptive-trigger effects and haptics (see below). Without it the console
sees a controller like a DualShock 4 and sends rumble. A console that is still
waking up refuses the first connections: for `--retry-seconds` (20 by default, 0 for
none) a first connection is tried again every second, as in the app.

Lines on stdout, in order:

```
{"event":"connecting"}
{"event":"nickname","nickname":"PS5-123"}
{"event":"connected"}
... rumble, haptics, triggers, led, player_index, ... while it runs
{"event":"quit","reason":"stopped","text":"The session was stopped."}
```

#### Controller states (stdin)

```
{"buttons":513,"l2":0,"r2":255,"lx":0,"ly":-32768,"rx":1200,"ry":0,"touch":[{"id":0,"x":960,"y":540}]}
```

| Key | Range | Meaning |
| --- | --- | --- |
| `buttons` | whole number | one bit per button, table below |
| `l2`, `r2` | 0 to 255 | the triggers: 0 released, 255 all the way (a trigger that is only a button: 0 or 255) |
| `lx`, `ly` | -32768 to 32767 | left stick: x negative left, positive right; y **negative up**, positive down |
| `rx`, `ry` | -32768 to 32767 | right stick, the same |
| `touch` | list of up to 2 fingers | the touchpad: `{"id":n,"x":..,"y":..}`; `[]` or `null` lifts all |

- **A key a line leaves out keeps its value**: send whole states each time, or only
  what changed. Numbers out of range are clamped, fractions cut off.
- Only a state that differs from the last one goes to the console, so sending one on
  every read of the controller (250 a second and more) costs nothing. The library
  repeats the last state to the console by itself.
- A line it cannot read is skipped with
  `{"event":"warning","code":"bad_input","message":"..."}` (at most one a second), and
  the session goes on. Lines up to 4096 bytes.
- `touch`: x from 0 to 1919, y from 0 to 1079 on a PS5 and 0 to 941 on a PS4 (the
  DualSense's and the DualShock 4's own touchpad numbers). `id` tells fingers apart
  (any whole number, such as the controller's own finger id; without it, the place in
  the list); a finger with a new id is a new touch for the console. A third finger is
  left out. The touchpad *click* is the `TOUCHPAD` button.
- Motion (gyro and accelerometer) is not passed on yet.

Other lines on stdin:

| Line | What it does |
| --- | --- |
| `{"cmd":"stop"}` | ends the session (also when stdin ends: close stdin, or end CryptoPad) |
| `{"cmd":"standby"}` | puts the console into rest mode; the session then ends with `console_shutdown` |
| `{"login_pin":"1234"}` | the answer to `login_pin_request`: the passcode of the console's user, if it has one |
| `{"cmd":"take_over"}` | a game computer only: takes over from the app that plays there (`busy`, below); a console skips it with a warning |

#### The buttons

Bits of `buttons` (the library's `ChiakiControllerButton`). Map another controller
**by position**: the bottom face button is Cross, whatever it is called (as the SDL
GameController API's A, B, X, Y are).

| Bit | Value | Hex | PlayStation | Xbox / SDL GameController |
| --- | --- | --- | --- | --- |
| 0 | 1 | 0x0001 | Cross ✕ | A (bottom) |
| 1 | 2 | 0x0002 | Circle ○ | B (right) |
| 2 | 4 | 0x0004 | Square □ | X (left) |
| 3 | 8 | 0x0008 | Triangle △ | Y (top) |
| 4 | 16 | 0x0010 | D-pad left | D-pad left |
| 5 | 32 | 0x0020 | D-pad right | D-pad right |
| 6 | 64 | 0x0040 | D-pad up | D-pad up |
| 7 | 128 | 0x0080 | D-pad down | D-pad down |
| 8 | 256 | 0x0100 | L1 | LB, left shoulder |
| 9 | 512 | 0x0200 | R1 | RB, right shoulder |
| 10 | 1024 | 0x0400 | L3 | left stick pressed |
| 11 | 2048 | 0x0800 | R3 | right stick pressed |
| 12 | 4096 | 0x1000 | Options | Menu / Start |
| 13 | 8192 | 0x2000 | Create (PS5), Share (PS4) | View / Back |
| 14 | 16384 | 0x4000 | Touchpad click | SDL's touchpad button (none on an Xbox pad) |
| 15 | 32768 | 0x8000 | PS button | Xbox / Guide |

Bits above 15 are ignored: L2 and R2 are only `l2` and `r2`. Values from common
sources:

| Source | Sticks | Triggers |
| --- | --- | --- |
| SDL GameController (and pygame's `_sdl2.controller`) | the axis value as it is | axis value (0 to 32767) `>> 7` |
| pygame joystick, -1.0 to 1.0 | `round(v * 32767)` | trigger axis -1.0 to 1.0: `round((v + 1) * 127.5)` |
| DualSense / DualShock 4 HID report, 0 to 255, 128 centre | `(v - 128) * 256`, clamped | the byte as it is |
| XInput | x as it is; **y negated** (XInput's y is up) | the byte as it is |

#### What the console sends back (stdout)

| Line | Meaning |
| --- | --- |
| `{"event":"rumble","left":0..255,"right":0..255}` | the two motors: `left` the strong, low-frequency one, `right` the weak, high-frequency one. Stays until the next `rumble` (0, 0 stops) |
| `{"event":"haptics","left":0..255,"right":0..255}` | only with `--dualsense`: the DualSense's haptics, which a PS5 sends as sound, made into two strengths as ControlTogether does to rumble a controller with them. Sent when they change, and every 40 ms while not 0: apply each as a rumble of about 100 ms |
| `{"event":"triggers","left_type":N,"left":[10 bytes],"right_type":N,"right":[10 bytes]}` | only with `--dualsense`: adaptive-trigger effects, raw as the console sends them. They are the DualSense's own: `[right_type] + right` is the 11-byte right-trigger block of its output report, `[left_type] + left` the left one (SDL: `DS5EffectsState_t.rgucRightTriggerEffect` / `rgucLeftTriggerEffect` with `ucEnableBits1 \|= 0x04 \| 0x08`, sent with `SDL_GameControllerSendEffect`). Type 0x05 with zeros: no effect |
| `{"event":"led","r":..,"g":..,"b":..}` | the light bar colour the game wants |
| `{"event":"player_index","index":N}` | which player the controller is (the DualSense's player lights) |
| `{"event":"haptic_intensity","level":"off\|weak\|medium\|strong"}` | the console's setting for vibration: scale rumble and haptics by it |
| `{"event":"trigger_intensity","level":"off\|weak\|medium\|strong"}` | the console's setting for trigger effects |
| `{"event":"nickname","nickname":"PS5-123"}` | the console's name |
| `{"event":"login_pin_request","incorrect":false}` | the console wants its user's passcode: send `{"login_pin":"…"}` (`incorrect` is true when the last one was wrong) |
| `{"event":"warning",...}` | a line on stdin was skipped |
| `{"event":"quit","reason":"<code>","text":"<plain English>"}` | the session is over (with `"detail"` when there is more to say); always the last line but an `error` |

A session that ended by itself with an error prints its `quit`, then an `error` line
with the same code, and exits with 1. Stopped (`{"cmd":"stop"}`, stdin closed) and
`console_shutdown` exit with 0.

| Quit reason | Meaning |
| --- | --- |
| `stopped` | stopped from stdin (exit 0) |
| `console_shutdown` | the console went to rest mode or was turned off (exit 0) |
| `session_request_failed` | the console did not answer: address, rest mode, or Remote Play off |
| `connection_refused` | the console refused: Remote Play is off in its settings |
| `in_use` | another device uses Remote Play on this console (not tried again) |
| `remote_play_crashed` | Remote Play stopped working on the console: restart it |
| `version_mismatch` | the console speaks another version: check `--target` |
| `connect_failed`, `ctrl_failed`, `ctrl_refused` | the connection did not come up; `ctrl_refused`: register again |
| `connection_lost`, `console_disconnected` | the session broke off, or the console ended it |
| `regist_failed`, `unknown` | rare; see `detail` |

#### With a game computer

```
controltogether-pad play --host IP --target gc [--port 9413] [--retry-seconds 20]
stdin: {"id":"<its id>","app_id":"<32 hex digits>","pair_key":"<64 hex digits>"}
       then the same controller states as for a console
```

`app_id` and `pair_key`, as `pair` printed them, are needed; `id` may be sent and is
checked (a log line when another game computer answers there). This program asks for
the controllers only: a game computer of ControlTogether 1.0.0 or newer then plugs in the
controller and starts no picture, no sound and no screen sharing (it plays also while its
TV is off). One before 1.0.0 always sends a picture and sound: it gets asked for the
smallest it makes (its whole screen at 360 lines, 15 frames a second, 1 Mbit/s), and this
program throws both away without decoding them. stderr says which of the two it is. The
controller is the game computer's player 1, an Xbox 360 controller
there (the controller driver that comes with ControlTogether on Windows, uinput on
Linux and SteamOS): Cross is A, Circle B, Square X, Triangle Y, Options Start, Create
and the touchpad click are Back, the PS button is Guide. The fingers on the touchpad,
motion and `--dualsense` have no effect there. A game computer that does not answer
yet (it wakes up, its service starts) is asked again for `--retry-seconds`, each try
4 seconds long.

Lines on stdout, in order:

```
{"event":"connecting"}
{"event":"waiting","for":"picture"}
{"event":"connected","name":"steamdeck","kind":"steamdeck","pads":1,"game":"Celeste"}
... rumble while it runs
{"event":"quit","reason":"stopped","text":"The session was stopped."}
```

| Line | Meaning |
| --- | --- |
| `{"event":"waiting","for":"picture"}` | it answered and starts the session (its picture, before 1.0.0). `"choice"`: in Desktop Mode, its screen sharing asks on its own screen what to share, and somebody there has to choose (up to 3 minutes). `"mode_switch"`: it switches between Game Mode and Desktop Mode |
| `{"event":"connected","name":..,"kind":..,"pads":N}` | it plays. `pads` is how many controllers it could plug in: 0 with `"pads_problem"` saying why (a Mac game computer cannot add controllers; Linux without access to uinput, Windows without the driver). The session runs, but no game sees a controller. `game`: the game it runs, when it knows one |
| `{"event":"pads","count":N,"problem":"…"}` | that changed during the session |
| `{"event":"rumble","left":0..255,"right":0..255}` | player 1's motors, as for a console |
| `{"event":"busy","busy_with":"Alex on MacBook"}` | another app plays on it, and this one waits: `{"cmd":"take_over"}` takes over (that app's session ends), `{"cmd":"stop"}` or the end of stdin gives up (`stopped`, exit 0). A `{"cmd":"take_over"}` sent earlier takes over without this question |
| `{"event":"warning",...}` | a line on stdin was skipped, as for a console; `{"cmd":"standby"}` and `{"login_pin":…}` mean nothing to a game computer and are skipped with the code `unsupported` |
| `{"event":"quit",...}` | the session is over, as for a console |

| Quit reason | Meaning |
| --- | --- |
| `stopped` | stopped from stdin (exit 0) |
| `gc_stopped` | its `controltogether-host` stopped, or it went to sleep (exit 0) |
| `no_answer` | nothing answered at that address and port, also after `--retry-seconds`; on a Mac the `local_network` warning comes before the `quit` line |
| `not_paired` | it does not know this computer (any more: its owner removed it from the paired apps): pair again |
| `version_mismatch` | it speaks another version of the protocol: update ControlTogether there |
| `cannot_share` | it could not start its picture, which a game computer before 1.0.0 needs for every session; `detail` says why (from 1.0.0 a game computer whose screen is off says so there, though it plays with the controller only all the same) |
| `start_timeout` | it did not start in time, or nobody chose on its screen what to share |
| `taken_over` | another app took over |
| `sharing_ended` | its picture stopped for good; `detail` says why |
| `gc_ended` | it ended the session |
| `connection_lost` | nothing came from it for 6 seconds |
| `connect_failed` | the session did not come up for another reason; `detail` says what |

### A sketch in Python

```python
import json, subprocess, sys

def start_pad(exe, host, target, keys):
    flags = subprocess.CREATE_NO_WINDOW if sys.platform == "win32" else 0
    p = subprocess.Popen([exe, "play", "--host", host, "--target", target, "--dualsense"],
                         stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                         text=True, encoding="utf-8", bufsize=1, creationflags=flags)
    p.stdin.write(json.dumps({k: keys[k] for k in ("regist_key", "rp_key", "server_mac", "rp_key_type")}) + "\n")
    p.stdin.flush()
    return p   # read p.stdout line by line in a thread: json.loads(line)["event"]; drain p.stderr too

def send_state(p, buttons, l2, r2, lx, ly, rx, ry):
    p.stdin.write(json.dumps({"buttons": buttons, "l2": l2, "r2": r2,
                              "lx": lx, "ly": ly, "rx": rx, "ry": ry}, separators=(",", ":")) + "\n")
    p.stdin.flush()

# to end: p.stdin.write('{"cmd":"stop"}\n'); p.stdin.flush(); p.wait(timeout=5)
```

Read stderr too (or send it to a file): a pipe that nobody reads fills up and stops
the program.

With a game computer, pairing (once) and playing:

```python
def pair_gc(exe, host, port, ask_user_for_pin, app_id=None):
    args = [exe, "pair", "--host", host, "--port", str(port)] + (["--app-id", app_id] if app_id else [])
    p = subprocess.Popen(args, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL,
                         text=True, encoding="utf-8", bufsize=1)
    for line in p.stdout:
        event = json.loads(line)
        if event["event"] == "pin_shown":
            p.stdin.write(json.dumps({"pin": ask_user_for_pin(event["name"], event["on_screen"])}) + "\n")
            p.stdin.flush()
        elif event["event"] in ("paired", "error"):
            p.wait()
            return event   # paired: keep id, app_id, pair_key (a secret)

def start_gc(exe, host, port, paired):
    p = subprocess.Popen([exe, "play", "--host", host, "--port", str(port), "--target", "gc"],
                         stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                         text=True, encoding="utf-8", bufsize=1)
    p.stdin.write(json.dumps({k: paired[k] for k in ("id", "app_id", "pair_key")}) + "\n")
    p.stdin.flush()
    return p   # then send_state(p, ...) as for a console; "busy": offer to take over
```

### Systems

- **macOS** asks once whether the app may use the local network: allow it, or the
  program finds no console or game computer (`network`, `no_answer`). The question is
  about the app that starts it (CryptoPad, or the Terminal when trying it by hand). Said
  no once, or never asked (a program that is not signed is new to macOS with every
  build), nothing comes back: no error, only no answers. Then `discover` prints the
  `local_network` warning before `done`, and `pair` and `play` before their `no_answer`;
  the switch is under System Settings › Privacy & Security › Local Network.
- **Windows** may ask the firewall's question for `controltogether-pad.exe` on its first
  `discover`: allow private networks.
- Ports it uses: UDP 987 (PS4) and 9302 (PS5) to find and wake a console, TCP 9295
  and UDP 9296/9297 for the session, as every Remote Play app. A game computer: UDP
  9413 on the game computer for everything (finding, pairing, the session), UDP 9 for
  the magic packets.

## Building it

```
cmake -S pad -B build-pad -G Ninja && cmake --build build-pad
build-pad/pad-tests
```

It is a CMake project of its own, as the relay's: it builds the library's sources
without what Remote Play over the internet needs (curl, json-c, miniupnpc, libevent;
`pad/src/lanonly.c` stands in for it), without Opus, FFmpeg and Qt, and of co-play
(`coplay/`) only the game computer's protocol with what it needs (no WebRTC, relay,
Opus or STUN; `pad/src/gcrelaykeys.cpp` stands in for the relay's two X25519
functions). Its cryptography is all OpenSSL's libcrypto: X25519, ChaCha20-Poly1305,
HKDF, HMAC, SHA-256 and Elligator 2's numbers. It needs a C and a C++17 compiler,
OpenSSL, `protoc` and Python 3 with the `protobuf` module (nanopb's generator), and the submodules `third-party/nanopb`, `third-party/jerasure`,
`third-party/gf-complete` and `test/munit`; curl's headers come from
`third-party/curl` or the system. `scripts/ci/build-pad.sh linux|macos|windows`
builds, tests and packs it as the CI does (its header says how to run the Linux one
in Docker).

The tests (`test/pad.c`, also `pad-unit` in the app's own build) need no console:
the command line, the secrets line, the PIN and the pair keys, reading and writing
JSON (escaping, invalid UTF-8), controller lines with their ranges and fingers, the
filter that lets only changes through, 10,000 states in well under a second, haptics
and the quit reasons. `test/pad_gc.cpp` (`pad-gc-tests`) runs co-play's own game
computer side (what `controltogether-host` runs, without a capture) on 127.0.0.1 in
its own process and the commands against it: `discover` finds it with its adapters,
`pair` pairs with the PIN it shows (and fails with a wrong one), `play` asks for the
controllers only (and the smallest picture for one before 1.0.0, which starts it) with one
controller, a game computer of 1.0.0 starts no picture, its lines arrive there as player 1,
its rumble comes back, busy and taken over, stopped, unpaired, its service stopping, the
`local_network` warning on a Mac; and how a state becomes the game computer's controller. The build script also starts the
program against 127.0.0.1, where nothing answers, and checks what it prints.

**Not tried yet with a real console or game computer**: discovery, registration,
waking and a session use the library exactly as the app does (the same calls as
`gui/src/streamsession.cpp` with picture and sound off), and a game computer co-play's
protocol exactly as the app does (`gui/src/qmlbackend_gc.cpp`,
`gui/src/streamsession_gc.cpp`), tried against co-play's own game computer side; but
this program itself has not met a PS5, a PS4 or a running `controltogether-host`.
