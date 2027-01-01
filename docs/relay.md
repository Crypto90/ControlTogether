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

The relay is one program, `controltogether-relay`, that runs on any server: a rented
virtual server, a computer at a friend's with a good upload, a Raspberry Pi. It
needs no installation and no account. Before 0.9.0 it was called `psrpt-relay`
([a relay set up then](#a-relay-set-up-before-090) keeps working as it is).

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
2. **The program.** Every [release](https://github.com/Crypto90/ControlTogether/releases)
   has `controltogether-relay` for Linux (x86_64 and arm64, any distribution), Windows and
   macOS, one file each. Take the one of the **same version as your app**.
3. **Start it.**

   ```bash
   chmod +x controltogether-relay-*-linux-x86_64
   ./controltogether-relay-*-linux-x86_64
   ```

   On its first start it makes its identity and an access key, and prints its link:

   ```
   A new relay. Paste its link into the app (Host a session, Your own relay).
   Only hosts with its access key get in:

       controltogether-relay://203.0.113.7:9410/lkVMSPmW…?key=Ge06…

   Open UDP ports 9410 (the host and guests in the app) and 9411 (guests in a web
   browser) to this machine, in its firewall and in the router or cloud in front of it.
   ```

4. **Open the two UDP ports**, 9410 and 9411, in the server's firewall and, for a
   rented server, in its provider's firewall ("security group"). At home, forward
   them in the router to the machine that runs the relay.
5. **Paste the link into the app:** **Host…**, under **Players**, **Relay → Your own relay**.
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
docker run -d --name controltogether-relay --restart unless-stopped --network host \
    -v controltogether-relay:/data ghcr.io/crypto90/controltogether-relay
docker logs controltogether-relay          # the link
```

`--network host` lets the relay use the server's ports directly, which is what
guests in a web browser need. Without it, publish both ports
(`-p 9410-9411:9410-9411/udp`) and, if the relay cannot tell its address, name it
(`... ghcr.io/crypto90/controltogether-relay --address relay.example.org`). Its identity and
access keys are kept in the `controltogether-relay` volume and survive updates; the commands
below run in the container with `docker exec controltogether-relay /controltogether-relay key add NAME`. To build the image yourself:
`docker build -t controltogether-relay -f scripts/relay/Dockerfile .` from the repository.

### Running it for good (Linux, systemd)

```ini
# /etc/systemd/system/controltogether-relay.service
[Unit]
Description=ControlTogether relay
After=network-online.target
Wants=network-online.target

[Service]
ExecStart=/usr/local/bin/controltogether-relay
Environment=PSRPT_RELAY_DATA=/var/lib/controltogether-relay
User=controltogether-relay
Group=controltogether-relay
Restart=always

[Install]
WantedBy=multi-user.target
```

```bash
sudo install -m 755 controltogether-relay-*-linux-x86_64 /usr/local/bin/controltogether-relay
sudo useradd --system --home-dir /var/lib/controltogether-relay --create-home --shell /usr/sbin/nologin controltogether-relay
sudo systemctl enable --now controltogether-relay
journalctl -u controltogether-relay        # the link
```

On Windows, run `controltogether-relay-…-windows-x64.exe` in a terminal (Windows asks once
whether it may use the network: allow it). On a Mac the first start of a file
from the internet is blocked: run `xattr -d com.apple.quarantine controltogether-relay-…`
once, or allow it under **System Settings → Privacy & Security**.

### A relay set up before 0.9.0

Until 0.9.0 the relay was called `psrpt-relay`, and so were its files
(`psrpt-relay-<version>-…`), its image (`ghcr.io/crypto90/psrpt-relay`, which gets no
new versions) and the names in the examples above. A relay set up then keeps its
identity, keys and links; only the new file or image is named anew:

- **Run by hand or with systemd:** put the new file where the old one is, under the
  old name if your service starts that one
  (`sudo install -m 755 controltogether-relay-<version>-linux-x86_64 /usr/local/bin/psrpt-relay`,
  then `sudo systemctl restart psrpt-relay`). The service, its user and its folder keep their
  names. Without `--data` and `PSRPT_RELAY_DATA` the relay goes on with the folder it had
  (`~/.config/psrpt-relay`, `%APPDATA%\psrpt-relay` on Windows) for as long as there is no
  `controltogether-relay` folder next to it.
- **With Docker:** start a new container from `ghcr.io/crypto90/controltogether-relay` with the
  volume you have (`-v psrpt-relay:/data`); in it, the program is `/controltogether-relay`
  instead of `/psrpt-relay`.
- The link it prints starts with `controltogether-relay://`, which apps from 0.9.0 on read. Older
  relays printed `psrpt-relay://`, which every app reads; a link of either kind keeps working.

## Who may use it: access keys

A relay takes only hosts whose link carries one of its **access keys**, so that a
relay run for a few friends carries nobody else's traffic. It makes the first one
on its first start. Every key has a label, whom it is for; neither the label nor
the key goes into the relay's log, and the key never goes to the guests.

```bash
controltogether-relay key add alex                    # a new key for Alex: prints the link to give Alex
controltogether-relay key add "Ko-fi: Ann" --days 31  # one that runs out (or --expires 2027-01-31)
controltogether-relay key list                        # labels, expiry, last use, hours and traffic
controltogether-relay key revoke alex                 # take it back
```

`keys.txt` keeps only a hash of each key, with its label and expiry: a key is shown
once, when it is made. A relay that runs reads the file again within two seconds
when it changes: a new key works at once, a revoked one ends the session that uses
it at once (its host is told, its guests are let go), and one that ran out lets no
new session in. What each key used is counted in `usage.txt`; with `--key-month-gb N`
a key that has sent N GB to its guests this month gets no relay until the 1st.

`--open` lets every host in that has the relay's link, without a key: for a relay
meant for anybody. The link alone does not tell anybody else's sessions: each
connection between a host and the relay is sealed with keys of its own, which only
those two have.

Running a relay for others, such as the project's relay for supporters, is in
[relay-operator.md](relay-operator.md).

## Options

| Option | |
| :--- | :--- |
| `--port N` | The UDP port for the hosts and guests in the app. Default 9410. |
| `--web-port N` | The UDP port for guests in a web browser. Default: the one after `--port`; `0` takes no browsers. |
| `--address NAME` | The name or address the relay is reached under, written into its links. Default: its address on the internet, as a STUN server sees it. A name such as `relay.example.org` stays valid when the address changes. |
| `--data DIR` | Where its identity (`identity.key`), access keys (`keys.txt`), their usage (`usage.txt`) and last link (`link.txt`) are kept. Default `$PSRPT_RELAY_DATA`, else `~/.config/controltogether-relay` (`%APPDATA%\controltogether-relay` on Windows), or `~/.config/psrpt-relay` (`%APPDATA%\psrpt-relay`) where a relay from before 0.9.0 keeps them and there is no `controltogether-relay` folder. |
| `--open` | Every host that has the link gets in, without an access key. |
| `--supporter-key KEY` | Also takes hosts with a signed supporter key of the project, checked with the project's public key `KEY` (or `$PSRPT_SUPPORTER_PUBKEY`). Only for the project's relay: see [relay-operator.md](relay-operator.md). |
| `--max-sessions N` | Hosts at once. Default 32. |
| `--max-guests N` | Guests at once, of all hosts together. Default 64. |
| `--key-month-gb N` | A fair-use share per access key: once the sessions of one key have sent N GB to their guests in a calendar month (UTC), it gets no relay until the 1st of the next; the session that crosses it ends. Counted in `usage.txt`, across restarts. Default 0: no share. See [relay-operator.md](relay-operator.md#a-share-per-key-and-month). |
| `--max-kbps N` | Asks every host to send at most N kbit/s for each guest, so that the relay's upload carries all its sessions: it says so when the host connects, and the app keeps its picture within it, also its own when it plays a console's picture (apps from 0.9.5 on; apps before send what they choose). The app keeps what the relay said for its next session, since the picture is chosen before the relay answers: a limit that is new or lower takes effect from a host's second session. Default 0: no limit. See [relay-operator.md](relay-operator.md#a-limit-for-each-guest). |
| `--new-identity` | A new identity: every link made before stops working, also those with keys. |
| `--stun LIST` | STUN servers (`host:port`, separated by commas), or `off`. Default: the ones the app asks. |
| `--version` | Print the version and the protocol it speaks. |
| `key add LABEL [--days N \| --expires DATE]` | A new access key, kept as its hash; prints the link with it and stops. |
| `key list` | The keys: label, added, expiry, last use, sessions, hours, traffic to the guests, and this month's traffic against the share. |
| `key revoke LABEL` | Takes back the keys with that label (or that key) and stops. |
| `key revoke ID` | Takes back the signed supporter key with that id (16 hex digits): written to `revoked.txt`. The relay also reads `revoked-shared.txt` next to it, where the project's relay fetches the project's list. |
| `link` | Prints the relay's link without a key and stops. |

## Good to know

- **Many hosts at once.** A relay serves several sharing sessions at the same time,
  each with its own guests (up to `--max-sessions`), but one session per access key:
  a second session with the same key while the first runs is told the relay is busy.

- **The same version.** The relay has to speak the same co-play protocol as the
  app. An app that finds a relay of another version says so; update the relay
  with the app. An older one that still speaks it works too. Behind it, once you made
  a new invite while you share, whoever joins in a web browser asks you to be let in.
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
  from you to the relay it asks your app for once, for everybody who lacks it. A
  piece a friend asks for a second time goes out twice (a relay of 0.8.3 or newer).
  The relay, and your app without one, sends each friend up to half of
  their picture again; to a line that loses more it sends a new start of the picture
  (a key frame) instead.
  The parity your app sends a friend far away (0.8.3) passes through the relay as
  it is, so it works with every relay.
- **Room size.** A room's size counts you: with a relay it holds up to **16
  players**, you and 15 friends; without one it stays at 8 (you and 7 friends),
  which is all an upload at home carries anyway. The **Room size** on the Host page
  and in the stream menu goes that far while a relay is set. Friends with an app or
  page from before larger rooms can still join, but only while the room has at most
  8 players: while one of them is in, the room takes no more, and a larger room
  already tells them it is full (your app's log says why). Everybody on the current
  version sees everybody. (Up to 0.8.0 the app let one friend more in: 16 and 8
  friends, and the app still joins such a room.)
- **Addresses.** Your friends, and everybody who joins a public room, learn the
  relay's address instead of yours. The relay knows your address, as your friends
  would without it.
- **When the project's relay turns your session away** (the key has run out or used its
  share, the relay is full or of another version, or it does not answer when you start),
  your app goes on without it, and a notice says so: friends then join your computer
  directly and learn its address. Strangers do not. If the viewer queue is on or was, if
  the room is public or your room link leads to it, your app first ends the queue, makes
  the room private, takes the link down and makes a new invite. Everybody who was in is
  out then, your friends too, and the old invites no longer work: send your friends the
  new one. With a relay of your own nobody can join until it works again.

## When friends cannot get in

Most friends get in without a relay, through the meeting point. Some cannot: when
both routers give every connection a new port, or one blocks this kind of traffic,
no direct way can be made. A relay gets them in, whatever their routers do, since
everybody sends to it. The apps say so where it happens:

- **A friend's app or page** that found the host but could not connect ends with
  what helps, the easiest first: home Wi-Fi instead of mobile data, the host's port,
  the host's relay (coplay/src/reachhelp.cpp, web/js/session.js).
- **The host** is told when a friend found the session at the meeting point and no
  word of theirs arrived within 25 seconds (`HostCallbacks::on_friend_unreached`, at
  most once in ten minutes): a card over the game with the same steps, and a message to
  send that friend (gui/src/qml/FirstFriendCard.qml). The port is left out where the
  router has no internet address of its own.
  The relay counts from the next time the host shares.

## Trouble

| The app says… | What to do |
| :--- | :--- |
| Connecting to your relay… (for long) | The relay does not run, or UDP port 9410 does not reach it, or the link is of another relay (or one that made a new identity). Check the firewall and the router or cloud in front of it, and that the address in the link is right. |
| needs an access key | The link has none, and the relay takes only hosts with one. Ask whoever runs it for a link with a key. |
| did not accept this access key | The key is not (or no longer) one of the relay's: revoked, or from another relay. Ask for a new link. |
| used its share for this month | The relay gives each key a share a month (`--key-month-gb`), and this one has used it. It works again from the 1st (UTC). |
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
both sides keys that nobody has without the relay's private key, `identity.key`
(and the relay checks the access key, which travels inside). What every guest gets goes up the trunk once, marked with the places of the guests it is for; what
the guests send comes down marked with who sent it. Browsers join through the
meeting point as before: the host hands their notes to the relay, whose WebRTC
side answers them. The trunk is described in
[coplay/include/coplay/relay.h](../coplay/include/coplay/relay.h), the guests'
protocol in [coplay/include/coplay/protocol.h](../coplay/include/coplay/protocol.h).
What a guest behind a relay can check of its host is in [host-proof.md](host-proof.md).
