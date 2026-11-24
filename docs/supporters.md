# Supporters

PSRemotePlayTogether is free, and stays free: the app, the page for web browsers
and every server you can run yourself. People who support the project on Ko-fi
get a **supporter key** that adds a few things on top. Nothing that exists is
taken away from anybody without one.

## What a supporter gets

| | What | Where |
|---|---|---|
| ♥ | A heart next to your name in every session, for everybody to see | everywhere you play |
| Relay | The project's relay, for when your upload is too small for all your friends | Settings → Network & invites → Relay |
| Room link | `https://play.gamernova.net/#r=yourname`: one address that always leads to the session you host, whatever invite it has | Settings → Supporter |
| Looks | Every look for the stream scenes: colours, a background and music of their own, in your stream and in OBS (each can also be bought on its own) | Settings → Stream scenes → Look |
| Credits | Your name in the credits if you like, and polls about what comes next | Ko-fi |

The key goes into **Settings → Supporter**. The app checks it there, by itself:
nothing is sent anywhere to check it. It runs out on the date it shows; the next
month's support brings the next key, which keeps your room link.

### The room link

Whoever opens your room link while you host gets into your session as with your
invite: in a web browser (the page looks up where it leads) or by pasting it into
the app's **Join**. While you host nothing, it says so. Your app keeps it pointing
at your session by itself, also after **New invite** or **End for everyone, new
invite**. Anybody who has the link can join like with an invite; with **Ask to
join** on the Host page you let each one in. One name at a time: taking another
one frees the first. After your support ends, the link says so, and the name stays
yours for 90 days.

### The heart

A host shows the heart next to a player whose key it has checked, and next to its
own name. Hosts and players with a version before 0.7.0 see no hearts. A build of
somebody else (a fork) knows no supporters.

## How the keys work

A supporter key is signed by the project, and anybody with the project's public
key can check it without asking a server:

```
psrpt-s1.<base64url payload>.<base64url signature>
payload:   {"v":1,"id":"<16 hex digits>","exp":<Unix seconds>}
signature: Ed25519 (RFC 8032) over the payload's bytes
```

The app (`coplay/include/coplay/supporter.h`), the relay and the room links
(`server/links/psrpt_links.php`, PHP's sodium) check the same way; the tests hold
all of them to the same key (`supporter_key_matches_a_known_signature`). The id
says who it is and stays the same in every renewed key; `exp` says until when.
The public key is built into the app (`PSRPT_SUPPORTER_PUBKEY`) and set on the
servers.

## For whoever runs the project

The tool is built with the tests: `build/coplay/supporter-keys`.

**Once: the key pair.** Keep the private key file safe and backed up (a password
manager or an offline copy). Whoever has it can make supporter keys; without it,
no key can be made that today's apps take.

```bash
build/coplay/supporter-keys new ~/PSRemotePlayTogether-supporter.key
```

It prints the public key. It goes into the build (`-DPSRPT_SUPPORTER_PUBKEY=...`,
the default in `CMakeLists.txt`), into `api/psrpt_links.config.php` on the
website (`PSRPT_SUPPORTER_PUBKEY`) and into the relay's settings.

**A new supporter** (a monthly supporter on Ko-fi):

```bash
build/coplay/supporter-keys issue ~/PSRemotePlayTogether-supporter.key --days 35
```

It prints the key (send it with the Ko-fi thank-you message) and, on the line
below, its id. Note the id next to the supporter's Ko-fi name.

**The next month** (the same supporter, the same room link):

```bash
build/coplay/supporter-keys issue ~/PSRemotePlayTogether-supporter.key --days 35 --id <their id>
```

`--until 2027-12-31` instead of `--days` gives a fixed end date, for a yearly
supporter.

**Checking a key** somebody sends: `supporter-keys check <public key> <key>`.

**Withdrawing a key** (it was shared publicly, a payment was taken back): put its id
on a line of its own in the revocation file the room links and the relay read
(`PSRPT_SUPPORTER_REVOKED`). The app does not read that list: a withdrawn key keeps
its heart until it runs out, which is never longer than its days.

### What it does not do

- It is not a lock on the app: the app is free software, and a changed build can
  show any heart it likes. The heart is a thank-you, not proof of anything. What
  costs real money (the relay's bandwidth, the room links' server) is checked on
  the project's servers.
- Keys are not tied to an account, an e-mail address or a device. Somebody who
  shares their key shares their extras; a key that turns up publicly is withdrawn.
