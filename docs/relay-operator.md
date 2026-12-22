# Running the project's relay for supporters

How to run `controltogether-relay` as **the project's relay**: the one the app offers on the
Host page as **The project's relay (for supporters)**. A supporter gets a supporter
key, pastes it there, and their friends join through the relay instead of their
computer. Everybody else can still run a relay of their own for free
([relay.md](relay.md)); this page is for whoever runs the project's.

**Names.** The program is called `controltogether-relay` since 0.9.0 (`psrpt-relay`
before: the release files were `psrpt-relay-<version>-…`). Everything around it on the
server keeps the name from before 0.9.0, which the project's relay was set up with, also on
a new server, so that the commands on this page fit every one of them: the service
`psrpt-relay.service`, its user and group `psrpt-relay`, its folder `/var/lib/psrpt-relay`,
the fetch `/usr/local/libexec/psrpt-relay-fetch-revoked` and its `psrpt-relay-revoked`
service and timer. Only the program file is `/usr/local/bin/controltogether-relay`.

The relay knows keys by their id and how much each was used, nothing else: no
names of players, no addresses in its log, nothing about payments. Who paid for a
key is kept wherever the keys are handed out (Ko-fi), not on the relay.

## What it takes

**Bandwidth is the cost.** The relay sends every guest the whole game stream:

| | per guest |
| :--- | :--- |
| PS5 at its default (1080p, 60 fps) | 15 Mbit/s out, about 6.8 GB per hour |
| 720p | 6 to 10 Mbit/s out, 3 to 4.5 GB per hour |
| A guest in a web browser | the same |
| Sound, voices, the session's state | well under 1 Mbit/s |

From each host it receives the stream once (15 Mbit/s for a PS5) plus what its
guests send back (little). A session with three friends at PS5 quality is about
45 Mbit/s out and 15 in, 20 GB per hour out. Ten such sessions at once need about
450 Mbit/s of upload on the server; a supporter who plays 20 hours a month with
three friends uses about 400 GB of traffic. `controltogether-relay key list` shows what each
key really used. So that one key cannot use up what is meant for all, each key has a
fair-use share a month ([below](#a-share-per-key-and-month)): 500 GB on the project's
relay. And so that the upload goes further, a relay can ask for at most so much for each
guest ([below](#a-limit-for-each-guest)): the project's asks for 10 Mbit/s, about 4.5 GB
per hour, so a session with three friends is about 30 Mbit/s out, 13.5 GB per hour.

The relay itself needs little else: a small virtual server (1 to 2 CPU cores,
512 MB of memory) carries dozens of sessions; the network card and the traffic
included in the plan are what to look at. It serves up to `--max-sessions`
sessions (default 32) and `--max-guests` guests (default 64) at once and turns
the next ones away with "full"; their sessions go on without the relay.

## Setting it up (Linux, systemd)

1. **The program, and a user of its own** that owns its folder (the key commands
   below run as that user too, so that the service can read what they write):

   ```bash
   sudo install -m 755 controltogether-relay-<version>-linux-x86_64 /usr/local/bin/controltogether-relay
   sudo useradd --system --home-dir /var/lib/psrpt-relay --create-home --shell /usr/sbin/nologin psrpt-relay
   ```

2. **The service.** `/etc/systemd/system/psrpt-relay.service` (the name from before 0.9.0, see above):

   ```ini
   [Unit]
   Description=ControlTogether relay
   After=network-online.target
   Wants=network-online.target

   [Service]
   ExecStart=/usr/local/bin/controltogether-relay --address relay.gamernova.net --max-sessions 32 --max-guests 96 --key-month-gb 500 --max-kbps 10000
   Environment=PSRPT_RELAY_DATA=/var/lib/psrpt-relay
   # The project's public key: the relay takes the supporter keys signed with its private half
   Environment=PSRPT_SUPPORTER_PUBKEY=<the project's public key, 43 characters>
   User=psrpt-relay
   Group=psrpt-relay
   Restart=always
   # Hardening: it needs nothing but its own folder and the network
   ProtectSystem=strict
   ReadWritePaths=/var/lib/psrpt-relay
   ProtectHome=yes
   PrivateTmp=yes
   NoNewPrivileges=yes

   [Install]
   WantedBy=multi-user.target
   ```

   ```bash
   sudo systemctl daemon-reload
   sudo systemctl enable --now psrpt-relay
   journalctl -u psrpt-relay -n 30    # it prints its link and the ports
   ```

3. **The firewall.** UDP 9410 (hosts and guests in the app) and 9411 (guests in
   a web browser), from anywhere:

   ```bash
   sudo ufw allow 9410:9411/udp      # or, with nftables: udp dport { 9410, 9411 } accept
   ```

   A cloud provider's own firewall ("security group") needs the same two ports.

4. **The name.** A DNS record for `relay.gamernova.net` (A, and AAAA if the server
   has IPv6) pointing **straight at this server**. Not through a web proxy or a
   CDN (BunkerWeb, Cloudflare and the like): they carry web traffic, not UDP.

5. **The identity into the app.** On its first start the relay makes its identity
   (`/var/lib/psrpt-relay/identity.key`). The app has to know its public half, so
   that it talks to this relay and no other:

   ```bash
   sudo -u psrpt-relay controltogether-relay link --data /var/lib/psrpt-relay
   #   controltogether-relay://relay.gamernova.net:9410/lkVMSPmW2...
   ```

   The last part of that link goes into the app's build: `PSRPT_RELAY_IDENTITY` in
   `gui/CMakeLists.txt` (next to `PSRPT_RELAY_ADDRESS`, which says
   `relay.gamernova.net:9410`). Only a build with both offers the project's relay.

   **Back up `identity.key`.** If it is lost, every app that was built with its
   public half can no longer reach the relay, until a new release carries a new
   one. Never run the relay with `--new-identity` for that reason.

## Keys

**Supporter keys are made with the project's key tool, not by the relay.** That
tool holds the private half of the project's key and signs each key: it says the
key's id (16 hex digits) and until when it is valid (`psrpt-s1.…`). The relay
needs no list of them: it checks the signature with the project's public key
(`PSRPT_SUPPORTER_PUBKEY` above) and the date, and lets in every valid key that is
not revoked. The same key works on every relay started with that public key, and
the private half never comes onto the server.

```bash
# Who used the relay, until when, when last, how much, and how much of this month's share
sudo -u psrpt-relay controltogether-relay key list --data /var/lib/psrpt-relay
#   Share per key: 500 GB to the guests a month. This month: 2026-12 (UTC); it starts over on the 1st.
#
#   LABEL                        ADDED      EXPIRES    LAST USED  SESSIONS    HOURS  GB GUESTS  GB THIS MONTH
#   supporter 3f9a0c51e2b7d406   -          in the key 2026-12-14        6     11.5       98.3  41.2 of 500
#
#   Revoked supporter keys: 0 in /var/lib/psrpt-relay/revoked.txt, 3 in the project's list
#   (/var/lib/psrpt-relay/revoked-shared.txt, fetched 2 minutes ago).

# Take one back before it runs out: by its id, the session that uses it ends within seconds
sudo -u psrpt-relay controltogether-relay key revoke 3f9a0c51e2b7d406 --data /var/lib/psrpt-relay
```

- Give the supporter **the key** that the key tool printed: they paste it on the Host
  page under **The project's relay**.
- **Run out:** the date is in the key itself. A key that ran out lets no new session
  in; a session that runs goes on until it ends. A supporter who renews gets a new
  key from the key tool.
- **Revoked:** usually in one place for everything, the project's list (below):
  within five minutes it applies here too. `key revoke ID` revokes on this relay
  alone: it writes the id to `revoked.txt` (one id per line; by hand works too). The
  running relay reads both lists again within two seconds of a change: no new session
  with that key, and the one that runs ends (its host is told, the session goes on
  without the relay).
- **One session per key at a time.** A second session with the same key while the
  first runs is told the relay is busy (and goes on without it).
- **Plain keys** of the relay's own (`key add LABEL`, kept as hashes in `keys.txt`;
  see [relay.md](relay.md)) work next to the supporter keys: for testing, or for a
  friend of the project. On its first start the relay makes one called `first`.
- **What the app says:** that the key is not valid or has run out, and that the session
  goes on without the relay: friends join the supporter's computer directly. Where
  strangers have the invite (viewer queue, public room, room link), the app closes those
  first and makes a new invite, which the supporter has to send to friends again
  ([relay.md](relay.md#good-to-know)).

## A share per key and month

`--key-month-gb N` gives every key a fair-use share: once the sessions of one key
(a supporter key by its id, or a plain key) have sent N GB to their guests in a
calendar month (UTC), it gets no relay until the 1st of the next month. A session
that crosses the share ends there; its host is told and goes on without the relay,
exactly as with a withdrawn key, and a new session with the key is turned away. The
app says: *Your key used its share of the project's relay for this month. Friends join
this computer directly until the 1st and so learn its internet address; your invites and
room work as before.* Or, where strangers have the invite, what it closed first
([relay.md](relay.md#good-to-know)). Development builds from before the share
hear that the key has run out, and go on without the relay as well.

The count is kept in `usage.txt` (written every minute and when the relay stops), so
it survives a restart; `key list` shows each key's use this month against the share.
Without the option (0, the default for anybody's own relay) there is no share; an
open relay counts no keys and has none. The project's relay runs with 500 GB: at its
10 Mbit/s for each friend (below), about 35 hours a month with three friends, 110 with one.

## A limit for each guest

`--max-kbps N` asks every host to send at most N kbit/s for each guest. The relay
says it in its welcome when a host connects, and the app (from 0.9.5 on) keeps all it
sends within it: the console's bitrate, a game of the host's own computer, a game
computer, a capture card. The host's own picture of a console is the same picture, so
it keeps within it too. The Host page says it under Relay: *Through the relay at most
10 Mbit/s for each friend: the picture keeps within it.*

The picture is chosen before the relay answers, so the app keeps what the relay said
for its next session. For the project's relay it starts from 10 Mbit/s, the limit the
project's relay has; for anybody's own relay from no limit, so a limit that is new or
lower there takes effect from a host's second session, and the host hears why the
first one may stutter. Apps before 0.9.5 do not know the limit and send what they
choose: the relay does not cut anything off, it only asks.

The project's relay runs with 10 Mbit/s (about 1080p at 60 frames a second as
streaming sites carry it): it keeps a full relay's upload within what the server has,
and with it the share per key lasts longer. Without the option (0, the default for
anybody's own relay) there is no limit: an own relay serves only its owner's friends,
who choose the picture themselves.

## One list of withdrawn keys

A supporter key is withdrawn in one place: the website's
`psrpt_links_data/revoked.txt` (`PSRPT_SUPPORTER_REVOKED`), which the room links, the
room list and the looks read. The website hands that list out at
`https://gamernova.net/api/psrpt_links.php?v=1&revoked=1` (one id per line), and a
systemd timer on the relay's server fetches it every five minutes into
`revoked-shared.txt` next to the relay's own `revoked.txt`. The relay reads both:
within five minutes of a line on the website, the key gets no relay either, and a
session with it ends.

- The fetch writes to a temporary file, checks that every line is an id (16 hex
  digits; an empty list is fine) and only then moves it into place. A fetch that
  fails, or an answer that is not such a list, keeps the last good list.
- It never touches `revoked.txt`: `key revoke ID` on the relay keeps working, and a
  key taken off the website's list is let in again unless it is also in
  `revoked.txt`.
- `key list` says how many ids each list holds and when the project's list was last
  fetched.

The fetch, `/usr/local/libexec/psrpt-relay-fetch-revoked URL FOLDER`, runs as the
relay's own user, as hardened as the relay:

```bash
#!/bin/bash
set -euo pipefail
url="$1"
dir="$2"
umask 077
tmp="$(mktemp "$dir/.revoked-shared.XXXXXX")"
trap 'rm -f "$tmp" "$tmp.list"' EXIT
curl --fail --silent --show-error --proto '=https' --max-time 30 --max-filesize 1000000 \
	--output "$tmp" "$url"
if grep -qvxE '[0-9a-f]{16}' "$tmp"; then
	echo "The answer is not a list of key ids: the last good list stays." >&2
	exit 1
fi
{ echo "# The project's list of withdrawn supporter keys, fetched from $url"; cat "$tmp"; } > "$tmp.list"
mv -f "$tmp.list" "$dir/revoked-shared.txt"
```

`/etc/systemd/system/psrpt-relay-revoked.service` and `psrpt-relay-revoked.timer`:

```ini
[Unit]
Description=Fetch the project's list of withdrawn supporter keys for the relay
After=network-online.target
Wants=network-online.target

[Service]
Type=oneshot
ExecStart=/usr/local/libexec/psrpt-relay-fetch-revoked "https://gamernova.net/api/psrpt_links.php?v=1&revoked=1" /var/lib/psrpt-relay
User=psrpt-relay
Group=psrpt-relay
ProtectSystem=strict
ReadWritePaths=/var/lib/psrpt-relay
ProtectHome=yes
PrivateTmp=yes
NoNewPrivileges=yes
```

```ini
[Unit]
Description=Fetch the project's list of withdrawn supporter keys for the relay every 5 minutes

[Timer]
OnBootSec=1min
OnUnitActiveSec=5min
RandomizedDelaySec=20s

[Install]
WantedBy=timers.target
```

```bash
sudo systemctl daemon-reload
sudo systemctl enable --now psrpt-relay-revoked.timer
sudo systemctl start psrpt-relay-revoked.service    # once now; then every 5 minutes
systemctl list-timers psrpt-relay-revoked.timer     # when next
journalctl -u psrpt-relay-revoked -n 5              # what the last fetches said
```

## What it keeps

In `/var/lib/psrpt-relay`, readable by the `psrpt-relay` user alone:

| File | |
| :--- | :--- |
| `identity.key` | its identity: back it up |
| `keys.txt` | its plain keys: their hashes, when added, until when, and the label |
| `revoked.txt` | the ids of supporter keys taken back on this relay (`key revoke ID`) |
| `revoked-shared.txt` | the project's list of withdrawn keys, fetched by the timer (written anew each time) |
| `usage.txt` | per supporter key (by id) and plain key (by hash): sessions, hours connected, bytes from the host and to the guests, last use, and the bytes to the guests this month (written every minute) |
| `link.txt` | its link without a key, for `key add` and `link` |

Its log (journalctl) says how many sessions and guests there are and how much
goes through, and when a key is turned away or revoked; never a label, a key, an
id or an address.

## Updating

Each release of the app has the relay of its version. A relay speaks one version of
the co-play protocol: apps of another one are turned away ("another version") and
go on without it. Update the relay together with the app:

```bash
sudo install -m 755 controltogether-relay-<new version>-linux-x86_64 /usr/local/bin/controltogether-relay
sudo systemctl restart psrpt-relay
```

A relay set up before 0.9.0 has the program at `/usr/local/bin/psrpt-relay`, which its
service starts. Either put the new file there under that name
(`sudo install -m 755 controltogether-relay-<new version>-linux-x86_64 /usr/local/bin/psrpt-relay`),
or change `ExecStart=` in `psrpt-relay.service` to `/usr/local/bin/controltogether-relay`
(then `sudo systemctl daemon-reload`). A script of your own that picks the downloaded file
by its name has to look for `controltogether-relay-<version>-linux-<arch>` from 0.9.0 on.

Sessions that run during the restart lose the relay for a few seconds and come
back by themselves; identity, keys, revocations and usage (with this month's count)
stay.
