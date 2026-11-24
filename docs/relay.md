# A relay of your own

Without a relay, the host's computer sends the game to every friend on its own:
four friends at 15 Mbit/s each take 60 Mbit/s of upload, more than most home
connections have. With a relay, the host sends the game **once**, to a server of
their own, and the relay sends it on to every friend. The upload at home stays
the same however many play along.

```
 without a relay                         with a relay

 host ──15──► friend                     host ──15──► relay ──15──► friend
  │  ──15──► friend                                     │  ──15──► friend
  └──15──► friend                                       └──15──► friend
   45 Mbit/s up at home                    15 Mbit/s up at home
```

The relay is one program, `psrpt-relay`, that runs on any server: a rented
virtual server, a computer at a friend's with a good upload, a Raspberry Pi. It
needs no installation and no account.

## What it is, and what it is not

- **It is yours.** Nothing of it runs on gamernova.net. The meeting point there
  still only introduces players (it tells guests to go to the relay), and never
  carries a session. Picture, sound and controllers go between your computer,
  your relay and your friends.
- **Toward your friends the relay is the host.** They join it with your invite,
  in the app or in a web browser, exactly as they would join you. Friends need
  nothing new: any app of the same version as yours works, and so does the page
  for web browsers.
- **Everything you decide stays with your app.** Who gets in, who plays, the chat,
  removing and blocking a player, the room size: your app does all of it as
  before, and shows every friend as before. The relay only passes everything on.
- **It sees your sessions.** To let your friends in, the relay needs your
  session's key, which your app gives it. Run it only on a server you trust, as
  you would trust your own computer.

## Setting it up

1. **A server.** It needs a public IP address (or a router in front of it that
   forwards two ports to it), and an upload of about the stream's bitrate times
   the number of friends: 15 Mbit/s per friend at the PS5's default quality.
   The relay itself needs very little: any small server or a Raspberry Pi 4 does.
2. **The program.** Every [release](https://github.com/Crypto90/PSRemotePlayTogether/releases)
   has `psrpt-relay` for Linux (x86_64 and arm64, any distribution), Windows and
   macOS, one file each. Take the one of the **same version as your app**.
3. **Start it.**

   ```bash
   chmod +x psrpt-relay-*-linux-x86_64
   ./psrpt-relay-*-linux-x86_64
   ```

   On its first start it makes its identity and an access key, and prints its link:

   ```
   A new relay. Paste its link into the app (Host a session, Your own relay).
   Only hosts with its access key get in:

       psrpt-relay://203.0.113.7:9410/lkVMSPmW…?key=Ge06…

   Open UDP ports 9410 (the host and guests in the app) and 9411 (guests in a web
   browser) to this machine, in its firewall and in the router or cloud in front of it.
   ```

4. **Open the two UDP ports**, 9410 and 9411, in the server's firewall and, for a
   rented server, in its provider's firewall ("security group"). At home, forward
   them in the router to the machine that runs the relay.
5. **Paste the link into the app:** **Host…**, under **Players**, **Your own relay**.
   From then on every invite, the meeting point and a public room lead your
   friends to the relay. Empty the field to have them join your computer again.

While you share, the stream menu says whether the app is connected to the relay,
and the relay prints who joins:

```
2026-11-24 20:31:02  A host connected
2026-11-24 20:31:40  2 guests (1 in a web browser), 15.2 Mbit/s from the host, 30.1 Mbit/s to the guests
```

### With Docker

```bash
docker run -d --name psrpt-relay --restart unless-stopped --network host \
    -v psrpt-relay:/data ghcr.io/crypto90/psrpt-relay
docker logs psrpt-relay          # the link
```

`--network host` lets the relay use the server's ports directly, which is what
guests in a web browser need. Without it, publish both ports
(`-p 9410-9411:9410-9411/udp`) and, if the relay cannot tell its address, name it
(`... ghcr.io/crypto90/psrpt-relay --address relay.example.org`). Its identity and
access keys are kept in the `psrpt-relay` volume and survive updates; the commands
below run in the container with `docker exec psrpt-relay /psrpt-relay --add-key NAME`. To build the image yourself:
`docker build -t psrpt-relay -f scripts/relay/Dockerfile .` from the repository.

### Running it for good (Linux, systemd)

```ini
# /etc/systemd/system/psrpt-relay.service
[Unit]
Description=PSRemotePlayTogether relay
After=network-online.target
Wants=network-online.target

[Service]
ExecStart=/usr/local/bin/psrpt-relay
Environment=PSRPT_RELAY_DATA=/var/lib/psrpt-relay
DynamicUser=yes
StateDirectory=psrpt-relay
Restart=always

[Install]
WantedBy=multi-user.target
```

```bash
sudo install -m 755 psrpt-relay-*-linux-x86_64 /usr/local/bin/psrpt-relay
sudo systemctl enable --now psrpt-relay
journalctl -u psrpt-relay        # the link
```

On Windows, run `psrpt-relay-…-windows-x64.exe` in a terminal (Windows asks once
whether it may use the network: allow it). On a Mac the first start of a file
from the internet is blocked: run `xattr -d com.apple.quarantine psrpt-relay-…`
once, or allow it under **System Settings → Privacy & Security**.

## Who may use it: access keys

A relay takes only hosts whose link carries one of its **access keys**, so that a
relay run for a few friends carries nobody else's traffic. It makes the first one
on its first start. Every key has a name, the one of whom it is for; the name goes
into the relay's log ("A host connected with the access key "alex""), the key
never does, and it never goes to the guests.

```bash
psrpt-relay --add-key alex       # a new key for Alex: prints the link to give Alex
psrpt-relay --keys               # every key with its link
psrpt-relay --revoke-key alex    # take it back
```

The keys are kept in `keys.txt` next to the identity, one per line, the key and
then the name, and the file may also be edited by hand. A relay that runs reads it
again within two seconds when it changes: a new key works at once, and a revoked
one ends the session that uses it at once (its host is told, its guests are let
go). `--key KEY` adds a key for this run only.

`--open` lets every host in that has the relay's link, without a key: for a relay
meant for anybody. The link alone does not tell anybody else's sessions: each
connection between a host and the relay is sealed with keys of its own, which only
those two have.

Whoever runs a relay for others (a relay for the project's supporters, say) keeps
everything about who pays outside the relay: it only knows keys and their names.

## Options

| Option | |
| :--- | :--- |
| `--port N` | The UDP port for the host and guests in the app. Default 9410. |
| `--web-port N` | The UDP port for guests in a web browser. Default: the one after `--port`; `0` takes no browsers. |
| `--address NAME` | The name or address the relay is reached under, written into its links. Default: its address on the internet, as a STUN server sees it. A name such as `relay.example.org` stays valid when the address changes. |
| `--data DIR` | Where its identity (`identity.key`), access keys (`keys.txt`) and last link (`link.txt`) are kept. Default `$PSRPT_RELAY_DATA`, else `~/.config/psrpt-relay` (`%APPDATA%\psrpt-relay` on Windows). |
| `--open` | Every host that has the link gets in, without an access key. |
| `--key KEY` | A further access key, for this run only. |
| `--add-key NAME` | A new access key for NAME, kept in `keys.txt`; prints its link and stops. |
| `--revoke-key NAME` | Takes back the key of that name (or that key) and stops. |
| `--keys` | Lists the access keys with their links and stops. |
| `--link` | Prints the relay's link and stops (with the key, if it has exactly one). |
| `--new-identity` | A new identity: every link made before stops working, also those with keys. |
| `--stun LIST` | STUN servers (`host:port`, separated by commas), or `off`. Default: the ones the app asks. |
| `--max-guests N` | Guests at once, on their way in or in. Default 64. |
| `--version` | Print the version and the protocol it speaks. |

## Good to know

- **One session at a time.** A relay serves one sharing session. A second host
  that may use it is told that the relay is busy and tries again until the first
  one stops.
- **The same version.** The relay has to speak the same co-play protocol as the
  app. An app that finds a relay of another version says so; update the relay
  with the app.
- **A link with a key.** Whoever has it can use your relay, that is your server's
  bandwidth, but cannot join your sessions with it: that takes an invite. If one
  got out, revoke its key; `--new-identity` makes every link ever printed useless.
- **What goes through it once.** The game's picture and sound, and the controller
  feedback. Each friend's voice and webcam go to your computer and back to the
  relay once, whoever listens; everything else between your app and a friend
  (the session's state, the chat) is small.
- **A little more delay.** A friend's controller now goes friend → relay → you
  and the picture you → relay → friend. With a relay close to you or to your
  friends that is a few milliseconds; a relay on another continent adds more.
- **Lost packets.** The relay keeps the last seconds of the picture and sends a
  friend what got lost on the way from the relay itself; what got lost on the way
  from you to the relay it asks your app for once, for everybody who lacks it.
- **Room size.** With a relay a room holds up to **16 friends** (17 players with
  you); without one it stays at 8, which is all an upload at home carries anyway.
  The **Room size** on the Host page and in the stream menu goes that far while a
  relay is set. Friends with an app or page from before larger rooms can still join,
  but only while the room has at most 8 friends: while one of them is in, the room
  takes no more, and a room with more already tells them it is full (your app's log
  says why). Everybody on the current version sees everybody.
- **Addresses.** Your friends, and everybody who joins a public room, learn the
  relay's address instead of yours. The relay knows your address, as your friends
  would without it.

## Trouble

| The app says… | What to do |
| :--- | :--- |
| Connecting to your relay… (for long) | The relay does not run, or UDP port 9410 does not reach it, or the link is of another relay (or one that made a new identity). Check the firewall and the router or cloud in front of it, and that the address in the link is right. |
| needs an access key | The link has none, and the relay takes only hosts with one. Ask whoever runs it for a link with a key. |
| did not accept this access key | The key is not (or no longer) one of the relay's: revoked, or from another relay. Ask for a new link. |
| it is of another version | Download the relay of your app's version. |
| it serves another sharing session | Another app shares through this relay right now. |
| its name … cannot be found | The name in the link does not resolve. Check it, or use the address. |

If the relay printed a link with an address of its own network (`192.168.…`), it
could not find its address on the internet: start it with `--address` and its
public address or name, or correct the address in the pasted link.

## How it works

The relay terminates every guest's connection itself, with the keys of that
connection, exactly as a host does. Toward the host it keeps one encrypted
connection, the trunk: an X25519 key agreement between a key pair the app makes for
each connection and the relay's identity, whose public half is in the link, gives
both sides keys that nobody else has (and the relay checks the access key, which
travels inside). What every guest
gets goes up the trunk once, marked with the places of the guests it is for; what
the guests send comes down marked with who sent it. Browsers join through the
meeting point as before: the host hands their notes to the relay, whose WebRTC
side answers them. The trunk is described in
[coplay/include/coplay/relay.h](../coplay/include/coplay/relay.h), the guests'
protocol in [coplay/include/coplay/protocol.h](../coplay/include/coplay/protocol.h).
