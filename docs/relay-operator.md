# Running the project's relay for supporters

How to run `psrpt-relay` as **the project's relay**: the one the app offers on the
Host page as **The project's relay (for supporters)**. A supporter gets a supporter
key, pastes it there, and their friends join through the relay instead of their
computer. Everybody else can still run a relay of their own for free
([relay.md](relay.md)); this page is for whoever runs the project's.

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

**Supporter keys are made with the project's key tool, not by the relay.** That
tool holds the private half of the project's key and signs each key: it says the
key's id (16 hex digits) and until when it is valid (`psrpt-s1.…`). The relay
needs no list of them: it checks the signature with the project's public key
(`PSRPT_SUPPORTER_PUBKEY` above) and the date, and lets in every valid key that is
not revoked. The same key works on every relay started with that public key, and
the private half never comes onto the server.

```bash
# Who used the relay, until when, when last, and how much (by the key's id)
sudo -u psrpt-relay psrpt-relay key list --data /var/lib/psrpt-relay
#   LABEL                        ADDED      EXPIRES    LAST USED  SESSIONS  HOURS  GB GUESTS
#   supporter 3f9a0c51e2b7d406   -          in the key 2026-12-14        6   11.5       98.3

# Take one back before it runs out: by its id, the session that uses it ends within seconds
sudo -u psrpt-relay psrpt-relay key revoke 3f9a0c51e2b7d406 --data /var/lib/psrpt-relay
```

- Give the supporter **the key** that the key tool printed: they paste it on the Host
  page under **The project's relay**.
- **Run out:** the date is in the key itself. A key that ran out lets no new session
  in; a session that runs goes on until it ends. A supporter who renews gets a new
  key from the key tool.
- **Revoked:** `key revoke ID` writes the id to `revoked.txt` (one id per line; by
  hand works too). The running relay reads it again within two seconds of a change:
  no new session with that key, and the one that runs ends (its host is told, the
  session goes on without the relay).
- **One session per key at a time.** A second session with the same key while the
  first runs is told the relay is busy (and goes on without it).
- **Plain keys** of the relay's own (`key add LABEL`, kept as hashes in `keys.txt`;
  see [relay.md](relay.md)) work next to the supporter keys: for testing, or for a
  friend of the project. On its first start the relay makes one called `first`.
- **What the app says:** a key that is not valid or has run out, and the session goes
  on without the relay: the friends join the supporter's computer directly, as
  without one. Nothing breaks, it is only slower for a small upload.

## What it keeps

In `/var/lib/psrpt-relay`, readable by the `psrpt-relay` user alone:

| File | |
| :--- | :--- |
| `identity.key` | its identity: back it up |
| `keys.txt` | its plain keys: their hashes, when added, until when, and the label |
| `revoked.txt` | the ids of supporter keys taken back |
| `usage.txt` | per supporter key (by id) and plain key (by hash): sessions, hours connected, bytes from the host and to the guests, last use (written every minute) |
| `link.txt` | its link without a key, for `key add` and `link` |

Its log (journalctl) says how many sessions and guests there are and how much
goes through, and when a key is turned away or revoked; never a label, a key, an
id or an address.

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
