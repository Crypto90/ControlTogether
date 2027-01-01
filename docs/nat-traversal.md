# Joining without opening a port

How a friend reaches a host whose router has no forwarded port, what that needs
on a server, and where it ends. Decided on 2026-11-20: **the meeting point only
introduces the two sides; it never carries a session's traffic.** Connections
that cannot be made directly stay impossible, and the host then has to open the
port (or use a mesh VPN) as before.

## The short version

- A host with a forwarded port works exactly as before and does not depend on
  anything new. The invite still carries the host's address and a guest always
  tries it directly.
- In addition, both sides leave a short sealed note with their own addresses at
  a **meeting point** (one small HTTPS endpoint), read each other's note, and
  send to each other at the same time. Routers let the answer to something they
  have just seen going out come back in, so the two streams meet: *UDP hole
  punching*.
- The meeting point stores a few hundred bytes per session for half a minute, and
  for up to ten minutes which host the room is for. It is never given a session key, so it
  cannot read the notes (a public room's key is in the room list, for everybody).
- Since 0.7.0 the app also asks the host's router to forward the sharing port and
  the port for browsers while it shares (UPnP, see "The router opens the ports"
  below). Where the router does, every row of the table below becomes the first one.

## What works and what does not

| Host's connection | Guest's connection | Result |
| --- | --- | --- |
| Port forwarded (by hand, or by the app through UPnP), or public address | anything | direct, as before |
| Ordinary home router, no port forwarded | ordinary home router | hole punching |
| DS-Lite / carrier NAT that keeps one port per socket | ordinary router | hole punching (IPv4), or IPv6 if both have it |
| IPv6 on both sides, firewalls closed | | hole punching over IPv6 |
| "Symmetric" NAT (a new port for every destination) | router that only checks the address | usually works: the other side learns the port from the first packet |
| Symmetric NAT | router that checks address *and* port (most of them) | **does not work** |
| Symmetric NAT | symmetric NAT | **does not work** |
| A firewall that blocks UDP altogether (some companies, schools, hotels) | | **does not work** |

Only a relay that carries the whole stream closes the last three rows. That is
several Mbit/s per guest for as long as they play, so it is optional: a host's
own relay, or the project's relay for supporters (`docs/relay.md`). The app says
which case it is in (see "What the app shows"), so that a host knows when
forwarding the port or a relay is still necessary.

Mobile networks and some fibre providers use symmetric NAT; most cable and DSL
routers do not.

## The pieces

### 1. The session's own address (STUN)

The app already asks a STUN server for the computer's address on the internet.
For hole punching the question has to be asked **from the very socket the
session uses**, because a router's mapping belongs to one socket. Host and guest
now do that:

- a Binding Request from the session socket to the configured server (Google's
  and Cloudflare's by default, the same setting as before), repeated every 15
  seconds while sharing so that the router keeps the mapping;
- asking two servers tells the two kinds of router apart: the same public port
  from both means the mapping is stable (hole punching can work); different
  ports mean symmetric NAT.

For IPv6 no question is needed: the computer knows its global address. The
session socket now prefers the lasting address over the temporary one, the same
choice the IPv6 invite already makes.

### 2. The note

What each side leaves at the meeting point:

    version, role (host or guest), a random id, a counter,
    up to 8 addresses: public IPv4 (from STUN), address in the own network, global IPv6

The note is sealed with ChaCha20-Poly1305 under a key derived from the invite's
key (`HKDF(key, "psrpt coplay meet note")`), like the handshake packets. Whoever
does not hold the invite can neither read nor forge it.

### 3. The meeting point

One HTTPS endpoint, `POST` with form fields, plain-text answer:

    room   22 characters: HKDF(key, "psrpt coplay meet room"), so it cannot be turned back into the key
    id     16 hex digits, random per session, tells the notes in a room apart
    role   h or g
    note   the sealed note, base64url; empty removes it
    token  a host's: 32 hex digits only this host has, another one for each room

    psrpt-meet 1
    poll 3000
    note <sealed note of somebody with the other role>
    taken 1      to a host: another one holds the room
    ...

A host gets the guests' notes, a guest gets the host's. Notes expire after 30
seconds unless they are posted again. A sharing host posts every 3 seconds (the
server can ask for a slower pace with `poll`), a guest every 0.7 seconds while
it is connecting and not at all afterwards.

**Recent sessions** (the Join page of the app and the page for browsers) ask
whether a host shares now with one request as a guest whose note is empty: the
answer holds the host's note if there is one, and nothing of the guest stays in
the room (`coplay::LookForHost`). A browser cannot open an app's note
(ChaCha20-Poly1305), but its header says it is a host's note, and only who has
the invite knows the room. This works with every meeting point that speaks this
protocol; the server needs no change for it.

The reference implementation is one PHP file without dependencies,
`server/meeting-point/psrpt_meet.php`; `server/meeting-point/README.md` says how
to deploy it and what to tell a reverse proxy. The default in the app is
`https://gamernova.net/api/psrpt_meet.php`.

What the meeting point can see: the IP addresses of the computers that talk to
it (like any web server) and how many notes a room holds. What it cannot: who
the players are, which game, the session key, the addresses inside the notes.
What it cannot do: join a session, or make a host send packets anywhere, because
it cannot write a valid note. All of that rests on the session key, which only who
has the invite knows. A public room's invite is in the room list, so there everybody
knows it, and who runs the meeting point can, too.

Everybody who holds the invite can open the notes of that room. So a host also
shows a token: while its note is there, and for up to ten minutes after its last one,
no other host gets into the room, and only that host is given the guests' notes, which
hold their addresses. A host of an older app shows none and is not pushed out; only
hosts from 1.4.6 have the room to themselves. What a guest reads, the host's note,
everybody with the invite can read: in a public room without a relay the host's
address is known to who reads the list.
Whether the note is the host's or that of somebody else with the invite who was at the
meeting point first, a guest can tell if the invite names its host
([host-proof.md](host-proof.md)). The apps check that from 1.4.8 on and do not make such
invites yet.
"New invite" makes a new key and with it a new room. Guests who are in
get that key over their own encrypted connection (`NewKey`, 0x3d), so that they find
the host again. It comes from whoever hosts the session they are in, and their app
keeps it in place of the one they joined with, also for Join again and in Recent
sessions. A friend whose kept invite leads nowhere any more, or to somebody else,
needs the host's again. A computer's private key stays from session to session, unless
strangers may have it: after a session with the viewer queue or a room link on, there is
a new one before the next session's first note.

### 4. Punching

- The guest sends its join request (`Hello`) every 250 ms to every address it
  knows of the host: the one in the invite and the ones from the host's note.
- The host, when it finds a guest's note, sends a small sealed `Punch` packet to
  each of the guest's addresses every 200 ms for 6 seconds. That opens the
  host's router for the guest. A guest that receives a `Punch` from an address
  it did not know (symmetric NAT on the host's side) adds that address.
- As soon as a `Hello` gets through, the handshake is the usual one and the
  session runs directly between the two computers. Regular traffic keeps the
  routers' mappings open.

`Punch` is a new packet type that older versions ignore; the protocol version
stays 4. A guest gives the connection up to 12 seconds once it has found the
host's note, because the host only looks every 3 seconds.

### 5. The invite

Unchanged: `psrpt://203.0.113.7:9410/KEY`. Two additions that older versions
answer with "the invite is malformed":

- `psrpt://-/KEY` when the host has no address to put in (STUN switched off or
  failed): the host is found through the meeting point alone.
- `...?meet=example.org/psrpt_meet.php` when the host uses a meeting point of
  its own, so that guests need not configure anything.
  A guest's app then sends its request, which always has the same form, to that
  address: HTTPS only, and the address cannot carry a query.

## The router opens the ports (UPnP)

Since 0.7.0. Hole punching cannot get through every pair of routers (the table
above); a forwarded port can. Most home routers let a program on the network ask
for a forwarding (UPnP IGD), so the app does that itself while it shares,
instead of the host looking up how their router does it.

- **When.** Once the session is shared, for the sharing port (UDP 9410 unless
  changed) and the port all browsers come in on (UDP 9411, one above, see
  `docs/web-guests.md`), the same number outside and in, to the computer's
  address in its own network. Not with a relay: friends come in there, and this
  computer needs no open port. When the session ends, both forwardings are taken
  back; also when the app quits in the middle of a session (`aboutToQuit`, and
  once more when the program ends, `gui/src/coplayupnp.cpp`).
- **Leases.** Each forwarding is asked for with a lease of one hour and renewed
  after half of it (or of what the router says it keeps it for, never more
  often than every 30 seconds). A router that answers 725
  (OnlyPermanentLeasesSupported), 402 or 501 to a lease is asked again for a
  forwarding without an end, which is then only taken back when sharing stops. An
  app that crashes leaves a leased forwarding for at most an hour.
- **Nothing of somebody else's is touched.** Before asking, the app looks at what
  the router has for the port. Forwarded to another computer (or the router
  answers 718, ConflictInMappingEntry): left alone, and the host is told where it
  goes. Forwarded by hand to this computer: left exactly as it is, never taken
  back. A forwarding of this app's own (its description starts with
  `ControlTogether`, left behind by a session that ended without taking it
  back) is renewed and taken back like a new one.
- **No public address of its own.** The router says its own address on the
  internet side. Is that one of a private network or of carrier-grade NAT (10/8,
  172.16/12, 192.168/16, 100.64/10, DS-Lite's 192.0.0/24, 0.0.0.0 for a router
  that is not connected), a forwarding on it would lead no further than the next
  router: nothing is asked for, and the host is told that forwarding cannot help
  on this connection. A public one is the address of the Internet invite when the
  address lookup (STUN) found none.
- **Never in the way.** Everything runs on one thread of its own, one request
  after the other: the search for the router takes at most two seconds, each
  request to it a few. Nothing waits for it; the meeting point and hole punching
  work as before, side by side with it.
- **The setting.** Settings → Network & invites → **Open the ports on the router
  by itself**, on by default. The outcome is in the session log and in the stream
  menu (below).

Not done: NAT-PMP and PCP (Apple's and newer routers' protocols for the same, see
`docs/later.md`), and IPv6 pinholes (WANIPv6FirewallControl): over IPv6 hole
punching gets through home routers' firewalls already.

## What the app shows

In the stream menu, while sharing, one of:

- "Friends over the internet can join without a forwarded port, through the
  meeting point."
- "Your router gives every connection a new port (symmetric NAT). Friends with
  an ordinary router may still get in; if not, forward UDP port 9410."
- "No STUN server answers, so friends cannot be told this computer's address on
  the internet. Over IPv6 it may still work; otherwise forward UDP port 9410."
- "The meeting point cannot be reached: friends over the internet need UDP port
  9410 forwarded to this computer."
- "Another session already uses this invite, so friends over the internet do not
  find yours. Press New invite and send that one." (`taken`, above).
  A public room stands on the list of rooms only while the meeting point holds its
  invite's room for its host, also after a new invite. When another host has it, the
  room leaves the list, a notice says what helps, and it comes back once it is its
  host's again. A meeting point that does not answer for a while changes nothing.

followed by what the router said when it was asked to open the ports:

- Opened: "The app opened UDP ports 9410 and 9411 on your router for this
  session, so friends get in whatever their own router is like." This replaces
  the lines above (except that without the meeting point friends in a web browser
  cannot find the host).
- Already forwarded by hand: "Your router forwards UDP ports 9410 and 9411 to
  this computer, so friends get in whatever their own router is like."
- UPnP off, or no router answers: "Your router did not answer when asked to open
  the ports (UPnP is off there, or it has none). If a friend cannot connect,
  forward UDP ports 9410 and 9411 to this computer yourself."
- Forwarded to another computer: "Your router already forwards UDP port 9411 to
  another computer (192.168.1.77), so the app left it alone. If a friend cannot
  connect, change that in the router, or choose another port under Settings →
  Network & invites."
- Refused: "Your router did not open UDP port 9410 (Action not authorized). If a
  friend cannot connect, forward it to this computer yourself."
- No public address: "Your router has no internet address of its own
  (100.64.12.34): it is behind your provider's network or another router, so
  forwarding ports cannot help on this connection. Where a friend cannot get in,
  a relay helps (Host page, Your own relay)." The lines above then leave out
  "forward UDP port 9410".

Play Together has a field for the meeting point next to the STUN server. Empty
is the default, `off` never contacts one (neither when sharing nor when
joining).

A guest that cannot get through is told which of the cases it was: no answer at
all, host not at the meeting point, or host found but no way through the two
routers. In that last case the app and the page for browsers say what helps:
"What helps: your home Wi-Fi instead of mobile data, or the host forwarding UDP
port 9410 to their computer (Settings → Network & invites), or the same VPN for
both of you." The page names the port for browsers instead, "UDP 9411 unless they
changed it", since its link does not carry it.

## Being a good citizen towards the server

- One request every 3 seconds per sharing host, a handful per join. Requests are
  about 400 bytes, answers smaller.
- After any failure a sharing host waits (3 s, doubling up to 5 minutes), so a server
  that is down or an endpoint that does not exist never sees more than a few
  requests per minute from one app. The first retries come before the host's note
  runs out: a short failure costs it neither the note nor the room.
- Recent sessions are asked about every 15 seconds while the Join page is
  open, one request for each (at most eight).
- Nothing is sent when Play Together is not in use.

## Tested how

`build/coplay/coplay-tests` runs host and guest on one machine with a simulated
router in front of each socket (it drops what comes from an address the socket
has not sent to), a stand-in STUN server and a stand-in meeting point. That
proves the logic: closed ports fail without the meeting point and work with it,
an open port never waits for it, a wrong STUN answer is healed by the `Punch`.
`coplay-sim` can do the same against the real PHP file (`--meet`, `--closed`).

What one machine cannot show is how real routers behave. That needs a host and a
guest on two different internet connections, neither with a forwarded port; see
"Trying it with a friend" in `server/meeting-point/README.md`.

Opening the ports on the router: `build/gui/coplayupnp-test` checks what needs no
router (which addresses are not of the internet, leases and their renewal).
`python3 test/upnp/fake_igd.py build/gui/coplayupnp-test` runs it against a
stand-in router (SSDP and the WANIPConnection calls, on the loopback interface
only, so that no real router is ever asked) in ten cases: both ports opened,
renewed and taken back; a router that only takes forwardings without an end; a
port forwarded to another computer, listed or only answered with 718; one
forwarded by hand to this computer; one left behind by the app; carrier-grade
NAT; the app quitting in the middle of a session; a router that forgets
everything while sharing; no router at all. Not tried yet with real routers.

## Not done

- NAT-PMP / PCP (asking routers that do not speak UPnP to open the port), see
  `docs/later.md`. UPnP is done (above).
- A relay is not part of hole punching: it is the host's choice (`docs/relay.md`).
- Guessing the next port of a symmetric NAT. Unreliable, and noisy for routers.
