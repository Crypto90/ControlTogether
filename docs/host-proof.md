# Who the host is, and keys of a session's own

Since 1.4.8 a guest can check that whoever answers it is the one who made its invite, and two apps
that connect directly agree on keys of their own, which the invite alone does not give away.

For players that is one line in a session's details (the room panel in the apps, the stream menu in
a web browser):

| It says | It means |
|---|---|
| **Host checked:** it is the one who made your invite. | The host proved it with a key that only it has. |
| **Host checked** … Its relay is older … | The host proved it. The relay between you takes its keys from the invite: somebody who has the invite and sits on the way could listen in or change what arrives. |
| **Host not checked:** this invite cannot show who made it. | The invite is a random key, as all invites were before. It works as always. |

**The apps make no invite yet that names its host.** They check one they get, so that everybody can
once the first are handed out. Until then every session says "Host not checked". Old invites go on
working in both directions, and so do older apps, pages and relays.

If somebody answers who has the invite but cannot show that they made it, the app goes on looking for
the host; told to wait by them, it says **Still looking for your host**. If the host does not answer
either, it does not connect and says so. There is no "join anyway": ask the host for a new invite.

## An invite that names its host

An invite stays 16 bytes and looks like every other. One that names its host is made from the public
half of a P-256 key pair that the host makes for this invite and for nothing else:

    first 13 bytes   HKDF-SHA256(public key as a compressed point, "psrpt coplay invite of host")
    last 3 bytes     HKDF-SHA256(those 13 bytes, "psrpt coplay invite names its host")

The last three bytes say of the first thirteen that there is a key behind them. So the mark goes
wherever the invite goes (a link, a room code, a card, a list, an older app), and it cannot be taken
off: a guest with such an invite never settles for less. A random invite looks like one in one of 16.8
million cases; the apps do not make those, and make theirs anew should it be one.

Whoever sees the public half can work out the invite. It stands only in what is sealed with the
invite, never in a log, on a page or in the clear.

Signatures are ECDSA with SHA-256, 64 bytes (r, s). What is signed always starts with a label of its
own and a zero byte, so that no signature counts for anything else.

## Keys of a session's own

A guest in the app makes an X25519 key pair for each attempt to join and sends the public half `E`
with its Hello, in a field older hosts skip: `0x01`, the 32 bytes, zeros until the datagram has 160 bytes.
The Hello's nonce is then the first 16 bytes of SHA-256(`E`). The host takes `E` only if the nonce fits.
`H` is the SHA-256 of the guest's whole Hello, as it is before it is sealed. It goes into the keys and under the
signature, so that an answer is one to exactly this Hello, with this name and this player.

Once it lets the guest in, the host answers with a public half `X` of its own, and the session's keys
come from the invite and from both:

    HKDF-SHA256(invite | X25519(E, X) | E | X | H, salt = guest's nonce | host's nonce, label)
    labels: "psrpt coplay v2 guest to host", "psrpt coplay v2 host to guest", "psrpt coplay v2 confirmation"

Without a key on one of the two sides the keys are those of before, from the invite and both nonces.
Browsers have had keys of their own all along: WebRTC makes them.

## The host's answer

Only for a guest that sent a key, a block stands behind the Welcome, the Reject and the Waiting:

| Bytes | What |
|---|---|
| 2 | length of what follows |
| 1 | form: 1 |
| 1 | way: 1 a key of the host's, 2 signed, 3 both |
| 32 | the host's key `X` (ways 1 and 3) |
| 33 | the public key the invite is made from, compressed (ways 2 and 3) |
| 64 | the signature (ways 2 and 3) |
| 16 | confirmation (ways 1 and 3): HMAC-SHA256 with the confirmation key over everything before it |

Signed is: the label `psrpt host answer`, the packet's type, the way, `H`, `X` (way 3) and the SHA-256 of
what the host itself wrote into the answer. The guest's nonce, the host's and the connection's number are
not in it: a relay puts those in.

Every part is found by counting from the front; what comes after them is skipped, so that a later
version can add something. An answer whose block cannot be read, or is wrong, is no answer. A guest
never falls back to the older keys because of one.

With an invite that names its host, a guest takes:

- a **Welcome** only if it is signed;
- a signed **Reject** at once, with its reason. One that is not signed does not end the attempt; it only
  decides what is said at the end;
- a **Waiting** that is not signed as a reason to go on looking for longer. A relay whose door is full sends
  those by itself. It is shown as "Still looking for your host".

Signing costs the host something, so strangers get only so many answers: 40 at once and 10 a second for
each network they come from, 400 and 200 for all together. Above that no answer goes out, never one that
is not signed. Who is let in and who is not (yet) are counted apart, so that many at a closed door take
nothing from those who may come in. A guest whose turn is still to come keeps the place it had.

If two Hellos with the same key say different things, the host answers the one that came last until its guest
is in.

## Notes at the meeting point

The host's note says where it is ([nat-traversal.md](nat-traversal.md)). With an invite that names its host
both notes end with a block, inside what is sealed:

| Bytes | What |
|---|---|
| 2 | length of what follows |
| 1 | form: 1 |
| 1 | flags: 1 in the note for browsers: this host lets nobody in from a browser |
| 4 | when it was signed: minutes since 1970 (UTC) |
| 33 / 65 | the public key: compressed in the apps' note, whole in the one for browsers |
| 64 | the signature over the label (`psrpt host app note`, `psrpt host browser note`), the flags, the time and the whole note before the block |

A note counts for a day before and after that time, by the guest's clock; the host signs its notes again every
hour. A day, because the clocks of two devices may be hours apart. If the only note there is from another
day, the app and the page say so, and to check the date and time on both devices.

A guest uses the addresses in a note, and leaves one of its own, only once the note is proven. So that a
page finds it too, such a host keeps its note for browsers there all the time, also with nobody to answer and
with browsers switched off. Recent sessions and "Is a session open now?" count only a proven note.

Four browsers with eight addresses each no longer fit into one note with a block. Three are answered at once
and the fourth in the next round, a second or two later.

## Web browsers

WebRTC refuses a connection whose certificate is not the one the note names, and the note is signed: what
comes over that connection comes from the host. It carries no block there. The Hello's nonce is the first 16
bytes of SHA-256 over the label `psrpt browser nonce` and the SHA-256 fingerprints of both certificates, the
answering side's first, so that it belongs to this one connection. The name a guest has typed goes only to a
proven host.

## A new invite

`NewKey` (0x3d) brings who is in the new invite: its number (4 bytes) and its 16 bytes. Behind them the host
signs, with the key of the invite **this guest joined with**, however many new ones came since:

    u16 length | u8 form 1 | 64 signature
    signed: "psrpt host new invite", the invite joined with, the new one, its number, the guest's nonce

A guest whose host was checked takes only a signed one that names its host as well. Anything else it
ignores and does not acknowledge. A guest with an invite that names nobody takes it as before; the next
time it joins, it is checked.

## Friends may control this computer

The switch of that name ([remote-desktop.md](remote-desktop.md)) gives the computer to a friend by itself only
if two things hold: the friend proved who they are ([friends-protocol.md](friends-protocol.md)), and the
connection has keys of its own. That is a friend who joins directly with an app or page from 1.4.8 on. For a friend with an older
one, or through a relay, the host says so and lets them by hand in the player's menu.

## Relays

A relay ends every guest's connection itself ([relay.md](relay.md)) and takes its keys from the invite. It hands
the host's signature on, so a guest behind one can check its host; the keys between the guest and the relay are
not yet the session's own.

## Where it is

- Library: `coplay/include/coplay/hostproof.h`, `coplay/src/hostproof.cpp`; the guest's side in
  `client.cpp`, the host's in `host.cpp` and `host_relay.cpp`.
- Page: `web/js/hostproof.js`, used by `reach.js`, `session.js` and `recent.js`.
- Tests: `hostproof_*` and the `net_*` tests with a named host in `coplay/test/`,
  `test/web/hostproof.test.mjs` (the same numbers for the library and the page, in
  `test/web/hostproof-vectors.json`), and `scripts/ci/old-versions.sh` against released apps and relays.
- `coplay-sim host --named` hosts under an invite that names it.
