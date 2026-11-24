# Running the project's relay for supporters

How to run `psrpt-relay` as **the project's relay**: the one the app offers on the
Host page as **The project's relay (for supporters)**. A supporter gets an access
key, pastes it there, and their friends join through the relay instead of their
computer. Everybody else can still run a relay of their own for free
([relay.md](relay.md)); this page is for whoever runs the project's.

The relay knows keys and how much each was used, nothing else: no names of
players, no addresses in its log, nothing about payments. Who paid for a key is
kept wherever the keys are handed out (Ko-fi), not on the relay.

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
three friends uses about 400 GB of traffic. `psrpt-relay key list` shows what each
key really used.

The relay itself needs little else: a small virtual server (1 to 2 CPU cores,
512 MB of memory) carries dozens of sessions; the network card and the traffic
included in the plan are what to look at. It serves up to `--max-sessions`
sessions (default 32) and `--max-guests` guests (default 64) at once and turns
the next ones away with "full"; their sessions go on without the relay.

## Setting it up (Linux, systemd)

1. **The program, and a user of its own** that owns its folder (the key commands
   below run as that user too, so that the service can read what they write):

   ```bash
   sudo install -m 755 psrpt-relay-<version>-linux-x86_64 /usr/local/bin/psrpt-relay
   sudo useradd --system --home-dir /var/lib/psrpt-relay --create-home --shell /usr/sbin/nologin psrpt-relay
   ```

2. **The service.** `/etc/systemd/system/psrpt-relay.service`:

   ```ini
   [Unit]
   Description=PSRemotePlayTogether relay
   After=network-online.target
   Wants=network-online.target

   [Service]
   ExecStart=/usr/local/bin/psrpt-relay --address relay.gamernova.net --max-sessions 32 --max-guests 96
   Environment=PSRPT_RELAY_DATA=/var/lib/psrpt-relay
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
   sudo -u psrpt-relay psrpt-relay link --data /var/lib/psrpt-relay
   #   psrpt-relay://relay.gamernova.net:9410/lkVMSPmW2...
   ```

   The last part of that link goes into the app's build: `PSRPT_RELAY_IDENTITY` in
   `gui/CMakeLists.txt` (next to `PSRPT_RELAY_ADDRESS`, which says
   `relay.gamernova.net:9410`). Only a build with both offers the project's relay.

   **Back up `identity.key`.** If it is lost, every app that was built with its
   public half can no longer reach the relay, until a new release carries a new
   one. Never run the relay with `--new-identity` for that reason.

## Keys

```bash
# A key for a supporter, for a month: prints the link with the key, once
sudo -u psrpt-relay psrpt-relay key add "Ko-fi: Ann" --days 31 --data /var/lib/psrpt-relay
#   psrpt-relay://relay.gamernova.net:9410/lkVMSPmW2...?key=Ge06kq...

# Who has a key, until when, when it was last used, and how much
sudo -u psrpt-relay psrpt-relay key list --data /var/lib/psrpt-relay
#   LABEL                ADDED      EXPIRES    LAST USED  SESSIONS  HOURS  GB GUESTS
#   Ko-fi: Ann           2026-12-01 2027-01-01 2026-12-14        6   11.5       98.3

# Take one back: the session that uses it ends within seconds
sudo -u psrpt-relay psrpt-relay key revoke "Ko-fi: Ann" --data /var/lib/psrpt-relay
```

- Give the supporter **the key**, the part after `?key=` (the whole link works too):
  they paste it on the Host page under **The project's relay**.
- **A key is shown once.** `keys.txt` keeps only a hash of it, so a copy of the file
  gives nobody a key. A supporter who lost theirs gets a new one (`key add`), and the
  old one is revoked.
- **Run out:** `--days N` or `--expires YYYY-MM-DD` (to the end of that day, UTC).
  A key that ran out lets no new session in; a session that runs goes on until it
  ends. Without either, a key never runs out. For a supporter who renews, add a new
  key or edit the `expires=` date in `keys.txt`.
- **One session per key at a time.** A second session with the same key while the
  first runs is told the relay is busy (and goes on without it).
- The running relay reads `keys.txt` again within two seconds of a change, from
  these commands or by hand.
- **What the app says:** a key that is not valid or has run out, and the session goes
  on without the relay: the friends join the supporter's computer directly, as
  without one. Nothing breaks, it is only slower for a small upload.

## What it keeps

In `/var/lib/psrpt-relay`, readable by the `psrpt-relay` user alone:

| File | |
| :--- | :--- |
| `identity.key` | its identity: back it up |
| `keys.txt` | the keys' hashes, when added, until when, and the label |
| `usage.txt` | per key: sessions, hours connected, bytes from the host and to the guests, last use (written every minute) |
| `link.txt` | its link without a key, for `key add` and `link` |

Its log (journalctl) says how many sessions and guests there are and how much
goes through, and when a key is turned away or revoked; never a label, a key or an
address.

## Updating

Each release of the app has the relay of its version. A relay speaks one version of
the co-play protocol: apps of another one are turned away ("another version") and
go on without it. Update the relay together with the app:

```bash
sudo install -m 755 psrpt-relay-<new version>-linux-x86_64 /usr/local/bin/psrpt-relay
sudo systemctl restart psrpt-relay
```

Sessions that run during the restart lose the relay for a few seconds and come
back by themselves; identity, keys and usage stay.
