# Room codes

Since 0.9.8 every session you host has a **room code**: twelve digits such as `4721 0386 5590`
that a friend can type instead of pasting an invite. A code is easy to read out over voice chat,
to write on a whiteboard at a LAN party or to type with a controller. It leads to the same place
as the invite and is free for everybody.

## Hosting

- **Before you start**, the **Host…** page shows the code at the top of its invites, with **Copy**
  (for a private session; a public room gets an invite of its own for every session, and its
  code shows in the room panel once it is open).
- **While you host**, the room panel in the stream menu shows it next to **Invite**: the three
  groups of digits and **Room code**, which copies them.
- The code comes from the invite. **New invite** (or **End for everyone, new invite**) makes a new
  code, and the old one stops leading anywhere at once. On a computer your private invites, and
  with them the code, stay the same from session to session until you make a new one, or strangers
  may have them: after a session with the [viewer queue](viewer-queue.md) or your
  [room link](supporters.md#the-room-link) on, and when the project's relay turned such a session
  away ([relay.md](relay.md#good-to-know)), the app makes new ones and says so. Phones and tablets
  make new ones for every session.
- It **only works while you host**. When the session ends, the code is taken off the list.
- In **streamer mode** the digits are hidden (`•••• •••• ••••`); **Copy** still copies them.
- Who gets in is up to you as always, private session or public room: with **Ask to join** under
  **Who gets in** on the Host page you let each one in. On a computer a private session starts with
  **Join and play**; on phones and tablets every session starts with **Ask to join**.

## Joining

- **In the app:** **Join…**, type the twelve digits into the field where an invite goes (spaces
  or dashes are fine) and press **Join**. From the command line: `PSRemotePlayTogether join 123456789012`.
- **In a web browser:** type them into the field at the top of
  [play.controltogether.com](https://play.controltogether.com/) and press **Join**.
- The app or page looks the code up, then joins exactly as with the invite. A code that leads
  nowhere says "No room has this code right now": check the digits, or ask whether they still host.
- The digits come from the invite, so the app or page works them out again from what the code led
  to, and joins only if they are the ones you typed. If they are not, it says "This room code led to
  an invite that does not belong to it, so you were not connected": ask for their invite instead.

## How it works

Room codes work like [friend codes](friends-protocol.md#friend-codes): the server keeps what a code
stands for sealed under a name worked out from the code, and never sees the code or the invite.

- **The code** comes from the session's secret (the key in the invite), so that a new invite makes
  a new code and nothing more needs to be kept:
  `x = HKDF-SHA256(salt: none, ikm: secret, info: "psrpt room code", 60 bytes)`, drawn into twelve
  uniform digits as friend codes are (`TwelveDigits`: the first `u48(x[6i..6i+6])` below
  281 · 10¹², mod 10¹²). Whoever has the invite can work out the code, but that one can join already.
- **The alias**: `K = PBKDF2-HMAC-SHA256(the twelve digits, salt "psrpt room code", 200 000 rounds, 32)`,
  `y = HKDF(-, K, "psrpt code alias", 64)`; the alias id `A = y[0..32]`, the key `AK = y[32..64]`.
  Another salt than friend codes', so the same twelve digits never lead to a friend's link. The
  rounds make every guess cost what a real lookup costs (about 0.1 s in the app, 0.2 s in a browser).
- **What the list keeps**: `nonce || AES-256-GCM(AK, nonce, ad: A, invite [|| "\n" || link for browsers])`:
  the invite that works from anywhere (through the meeting point when it is on) and the link for web
  browsers, at most 2048 bytes.
- **The host's app** puts it on the [list of public rooms](../server/rooms) (`action=code`, with a
  token of its own) once the session is shared, again every minute and right away when the invite
  changes, and takes it back (`action=uncode`) when the session ends or gets a new invite. A code
  not sent again for three minutes leads nowhere. This happens for every session, listed or not.
  With the list switched off (**Settings → Network & invites**), there is no room code.
- **Looking one up**: `GET ?v=1&code=<A in hex>`; the answer is the sealed invite, which only the
  code opens. One network may look up 20 codes an hour, found or not. With a trillion codes and a
  few hundred sessions at a time, guessing one that leads anywhere is hopeless.
- **Checking what came back**: `code(secret of the invite) = the digits typed`, and the same for the
  link for browsers where there is one. Anything else, an invite that cannot be read included, is
  joined by nobody.
- **What the server sees**: the alias and the sealed bytes, the host's token (as a hash) and when it
  was last sent; like any web server, the address of whoever asks. Never the code, the invite or
  who joins.

The app's side is `coplay/src/roomcode.cpp` (the code, alias and sealing) and `CoPlayRoomCode` /
`CoPlayRooms::ResolveCode` in `gui/src/coplayrooms.cpp`; the phones' and tablets' is
`ct_room_code_open` in `mobile/core/src/ctmobile.cpp`; the page's is `web/js/roomcode.js`, held
to the same bytes by `test/web/friends-vectors.json` ("room_code"). Tests: `coplay-tests room_codes`,
`build/gui/roomcode-test` (against a stand-in list, or a real one with `ROOMCODE_TEST_LIST=`), and
`test/web/roomcode.test.mjs`.
