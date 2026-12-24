# The viewer queue

While you stream, your viewers can play with you, in turns. They get in line on the page for web browsers
or in the app, wait outside your room, and come in by themselves when it is their turn.

## For streamers

1. Share your game with a relay: the project's relay (a membership) or one of your own (Host page, *Relay*).
   The queue needs one, so that nobody in line, and nobody who plays, learns your address.
2. In the stream menu, open the room panel and press *Open* next to *Viewer queue*. Switch it on.
3. Put the link on your stream: the *Play* scene shows it with a QR code for phones while the queue is on, and
   *Copy* gives it to your chat bot or your Twitch panel. With a room link of your own (a membership) the link is
   `play.controltogether.com/r/<name>`; without one it is a longer one.
4. Viewers type `!join` and the code their page shows in your chat: that ties their place to their name there. The app
   reads Twitch's chat while you are logged in to Twitch in Settings, and since 1.4.5 every chat under Settings, *Chat*
   ([one chat for every platform](live-streaming.md#one-chat-for-every-platform); *!join from every chat* there). Subscribers,
   VIPs and moderators can go first; with *Only with a name from the chat* nobody else is called. The place itself
   belongs to the viewer's page or app: the first one to type its code gives it a name, and nobody after that.
5. The first ones are called at once. With a time limit (5, 15 or 30 minutes) a round ends by itself; with *No limit*
   it ends when you press *Round over* (the window's button, the key you choose there, a Stream Deck button or the
   [local automation](automation.md)'s `round-over`). Everybody from the queue leaves and the next ones come in.
   *Keep them a round* lets the same players go on.
6. *For everybody from the queue*: microphone, webcam and chat for each newcomer. Each one's own three switches in
   the lists change it for that one (an amber dot says so); a change for everybody replaces them. The player menu
   has the webcam and the chat in every room too.

The queue is switched on, and calls viewers, only while the relay is there. If the project's relay turns your
session away while the queue is on, or after it was, the queue ends and the room gets a new invite before your app
goes on without the relay, so that no viewer learns your address; a notice says so. Everybody who was in is out
then: send your friends the new invite.

Who is called and does not come in within a minute loses the turn (*Skip who isn't there*). *Newcomers may get in
line* off stops new places; switching the queue off ends every turn. On phones and tablets the queue works the same;
they read the chat while you are live from them (since 1.4.5).

**Your invite afterwards.** To play, a viewer's app gets your room's invite, for one turn. So when you switch the queue
off, the room gets a new invite, and a notice says so: who is in has it by themselves, the viewers do not. And once
the session is over, a computer makes a new private invite for the next one (phones and tablets have a new one for every
session anyway). Friends in your Friends list get in through your status as before; send everybody else the new one. A
console that reconnects, sleeps or gives way to another source is still the same session. On a computer the queue is off
then, and whoever is new and comes with an invite from before knocks, whatever **Who gets in** says, until there is a
new invite. A room link of your own leads to your room again once the queue is off: if it stands on your stream, choose
**Ask to join** under **Who gets in** first.

## A guest runs the queue

Your console or computer shares the game, and a friend in the room streams it on their own channel: their viewers can play too.
In the player menu, choose *Let Mika run the viewer queue* (a guest with the app, not a web browser: a browser cannot go live).

- Mika's app shows the queue's window (room panel, *Viewer queue*): on and off, *Round over*, *Keep them a round*, the lists,
  everybody's and each one's microphone, webcam and chat, and how it works. Mika's own key or Stream Deck button (`round-over`)
  ends a round.
- The *Play with Mika* card goes on Mika's stream, with the link and the QR code. The waiting page names Mika too.
- `!join` works in Mika's chats: Twitch's while Mika is logged in to Twitch in the app, on a phone while Mika is live.
- Your app keeps letting the viewers in, through your relay: nobody in line, and nobody who plays, learns your address. The queue
  needs your relay, as always.
- You can still change everything yourself; a QUEUE tag on Mika's picture says who runs it. *Take the viewer queue back*, or Mika
  leaving the room, gives it back to you, and everybody in line keeps their place.

## For viewers

Open the streamer's link on a computer, or scan the QR code with a phone. The page shows a code: type `!join` and the
code in the streamer's chat. Keep the page open: it shows your place and who plays, you hear a sound when you
are next, and it joins by itself when it is your turn. Connect your controller meanwhile. When the turn is over,
*Get in line again* puts you back in line.

Your place belongs to the page or app you wait with. If it shows somebody else's name, press *Not you? Get a new code*
(since 1.4.7, where the streamer's app has it too): you keep your place, and type the new code. Your name is on one place
at a time: with `!join` and the code of a second one it moves there, and the first one waits without it.

## How it is made

A streamer's viewers line up and play with the streamer, in turns. The viewers wait **outside** the room:
their page or app only talks to the queue server, never to the streamer, and gets no picture. Only who
plays joins the room, through the streamer's relay, so nobody in the queue learns the streamer's address.
That is why the queue needs a relay: the project's relay (a membership) or a relay of the streamer's own.

## Who does what

- **Queue server** (`server/queue/psrpt_queue.php`, self-hostable like the others): a mailbox. It keeps the
  line (who waits, their code, when they were last seen) and the streamer's last word (order, who is
  called with which ticket, what each may use). It decides nothing.
- **The streamer's app** (desktop, and the phone apps when they host): decides everything with one piece of
  logic in C++ (`coplay/include/coplay/viewerqueue.h`, `ViewerQueue`): the order (subscribers and VIPs
  first, if asked), who is called, rounds, missed calls, rights. It syncs with the server every ~2 s and
  reads the stream's chats for `!join CODE`.
- **The viewer's page or app** (web page, desktop app, Android, iOS): joins the line, shows the place, plays a
  sound when the turn is near and when it comes, then joins the room with the one-time ticket. While playing
  it obeys what the streamer allows: microphone, webcam, chat.

## The way in

The stream shows the streamer's room link (`play.controltogether.com/r/<name>`, a supporter's link) and,
for phones and tablets, its QR code. While the queue is on, the links server answers the link with the
queue (`"queue": "<id>"`) and **without** the room's invite: nobody gets into the room without a ticket.
A streamer without a room link (own relay, no membership) gets `play.controltogether.com/#q=<id>`.

The page shows a code (4 characters, no look-alikes). The viewer types `!join K7P2` in the streamer's
Twitch chat; the streamer's app, reading chat already (`user:read:chat`), gives that place the name and the
badges of the Twitch account (id, login, display name). Only that account could write the message, so the name is
its own without a Twitch login for viewers and without the app writing in chat. "Only with a name from the chat"
calls nobody without one; otherwise a typed name works too.

The place is not the account's but the device's, which holds it with its token at the queue server. The chat is open to
everybody, so a code typed there gives a place a name and nothing more:

- The first account that types a code names that place; another account after it changes nothing.
- One name is on one place in line. An account that types the code of a second place takes its name there; the first one
  stays where it is, under the name typed on its page, and its code can be used again.
- A device whose place shows a name that is not its own gets a new code from the server (`action=code`): the streamer's
  app sees another code on that place at the next sync and drops the name, the place stays. The app says in its word
  which code it knows each place by (`c`); the server gives out new ones only to an app that does, so that with an
  older one the code on the page stays the one that works.

An account of another platform goes the same way in the same field: `UC…` for YouTube, `t` and the number for TikTok
(`coplay::QueueAccountFrom()`), so older apps and the server need no change.

## Rounds

- **Viewers at once** (seats): 1 to the room's free places (15 with a relay, minus friends in the room).
- **A turn lasts**: 5, 15, 30 minutes or no limit. No limit: until the streamer presses **Round over**
  (button, a key of its own, Stream Deck action `round-over`). With a limit the round ends by itself.
- **Round over**: everybody who came from the queue leaves with "Your turn is over" (Bye `TurnOver`), and
  the next ones are called at once. **Keep them a round** starts the round again with the same players.
- **Called**: the viewer's page gets the ticket and the room's invite and joins by itself. It is the invite itself, not a
  link that leads to one. Who has not come in within 60 s (**Skip who isn't there**) loses the turn, and the next one is
  called. The page keeps both until the turn is over: loaded again meanwhile, it has **Join again**. Called while another
  room is being joined, the page and the apps join once nothing stands in the way; the apps for computers, iPhone and iPad
  also once another session is over. The page gives the place up when it is in another room, the Android app when one leaves
  the other session. The link of a queue one waits in keeps the place (on the page: opened in the same tab), and in one's
  turn it leads back in.
- **Nobody new in line** stops new entries; **End the queue** closes it for everybody.
- A viewer hears `turn-soon` when they are next (with a limit: 30 s before the round ends) and `turn-now`
  when called.

## Microphone, webcam, chat

Three switches **for everybody from the queue** (what each newcomer gets; a change goes to all at once)
and the same three **for one person**, in the lists and in the player menu (the player menu has them in
every room, not only with the queue). A change for everybody replaces earlier per-person changes of the
same kind. The host enforces them itself, so a modified app cannot get round them:

- microphone: the existing "Mute for everybody" (`silenced`, voice dropped by the host)
- webcam: new, `CamUp` from that guest is dropped before it is passed on
- chat: new, `ChatUp` from that guest is acknowledged and dropped

## Protocol (coplay, no version bump: everything is appended)

- **Hello**: a trailing `ticket` (str8) after the wears. A host that does not know a ticket admits as
  before; a ticket that this host does not hold (missed, used up) is refused.
- **Host**: `AddTicket(ticket, name, rights, valid_ms)`, `DropTicket`; a ticket lets its holder in past
  "Ask to join" and a locked room, once; its rights apply from the first moment. Its player comes back
  with it for as long as the turn lasts, also without naming it (pages before 1.4.7). `GuestInfo` names the
  ticket, `SetGuestCamBlocked`, `SetGuestChatBlocked`, `EndTurn(slot)` (Bye `TurnOver`, forgets the
  player so a later knock is a knock).
- **Session state**: a trailing byte with this guest's own rights (`kRightNoCamera`, `kRightNoChat`,
  `kRightFromQueue`). Older apps stop reading before it.
- **Bye** `TurnOver = 5`; older apps read it as "the session ended".

## A guest runs it (protocol, from 1.4.2)

- **Session state**: after the rights a trailing byte `queue_manager`, the slot of the guest the host lets run its queue (0: the
  host itself), to everybody; the rights are then written also when there are none. Older apps stop reading before it.
- **QueueNow** (host -> that guest, every second and at each change): on, allowed (the room shares through a relay), and the
  queue's state as a blob (`QueueStateJson`: the keys of the streamer's own queue window, the line cut to 100 with `lineCount`),
  made anew only when something but time changed; `age_ms` says how old it is, and the guest counts the round's clock and each
  call's `since` on from it.
- **QueueControlUp** (that guest -> host, sent three times, acted on once per `seq`, only from the guest the host chose):
  `Switch`, `Settings` (every setting at once), `RoundOver`, `KeepRound`, `Remove`, `Own`, `Proven` (a `!join CODE` from that
  guest's chats, with the account and its badges) and `Chat` (`on`: a chat is read for `!join`, `entry`: that guest's Twitch
  login; before 1.4.5 only the login). The host checks and does it
  with its own queue, exactly as if it had pressed it: tickets, invites and the queue server's token never leave the host.
- **Host**: `SetQueueManager(slot)` (only a guest of an app), `QueueManager()`, `SetQueueState(on, allowed, json, key)`,
  `on_queue_control`; the role ends when that guest leaves. **Client**: `on_queue_now`, `on_queue_state`, `SendQueueControl`.
- With a guest running it, the queue's word to the server names that guest (`host`) and that guest's Twitch login (`twitch`), so
  the waiting pages say *Play with Mika* and where to type `!join`.

## Queue server

`POST v=1&action=…`, JSON answers, flat files, hashed names, the patterns of psrpt_rooms.php:

| action | who | fields | answer |
|---|---|---|---|
| `open` | streamer | `queue`, `token`, `state` | `poll` |
| `sync` | streamer | `queue`, `token`, `state` | `entries` |
| `close` | streamer | `queue`, `token` | |
| `join` | viewer | `queue`, `entry`, `token`, `name`, `kind`, `ready` | `code` |
| `poll` | viewer | `queue`, `entry`, `token`, `ready` | `you`, `line`, `call` |
| `code` | viewer | `queue`, `entry`, `token` | `code` (a new one, from 1.4.7) |
| `leave` | viewer | `queue`, `entry`, `token` | |

`state` is the streamer's word as JSON: title, host name, seats, round, round end, open (new entries
welcome), and per entry: place, state (`wait`, `next`, `called`, `playing`, `missed`, `done`, `removed`),
Twitch name and badges, rights, and for a called entry the ticket and the web invite. A viewer's `poll`
reads only its own entry and the first names of the line. Entries not seen for 60 s are gone; a queue
whose streamer is not heard for 60 s is closed.
