/* SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL */

/*
 * ControlTogether on phones, tablets and TVs: the room's extras next to ctmobile.h, the same for the
 * Android and the iOS app. Music of one's own played to the room (as the desktop's music player,
 * gui/src/roommusicfiles.cpp: the list, shuffle and repeat here, the files decoded by the app), the
 * chat's emoji shortcodes and link previews (gui/src/chattext.cpp, gui/src/coplaylinkpreview.cpp),
 * and the stream statistics' compact line (gui/include/streamstats.h).
 *
 * Callbacks come from the library's threads, never the app's main thread; buffers are valid only
 * during the call.
 */

#ifndef CTROOM_H
#define CTROOM_H

#include "ctmobile.h"

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ------------------------------------------------------------------ music of one's own to the room */

/*
 * Music files from this device played to the room, as the desktop app's music player: as a guest
 * where the host lets guests play music to the room (the last who starts plays), or as the host.
 * The list, what plays, shuffle and repeat live here; the app reads each file's tags and cover and
 * decodes it when asked (ct_music_callbacks.open). The sound goes out as the room's music: Opus,
 * 48 kHz stereo, 128 kbit/s, 20 ms frames, in real time.
 */
typedef struct ct_music ct_music;

enum
{
	CT_MUSIC_REPEAT_OFF = 0,
	CT_MUSIC_REPEAT_ALL = 1,
	CT_MUSIC_REPEAT_ONE = 2
};

typedef struct ct_music_callbacks
{
	void *user;
	/*
	 * Decode the file `uri` from `position_ms` on, on a thread of the app's: its sound goes to
	 * ct_music_feed(music, gen, ...) as long as that returns 1, and at the file's end (or when it
	 * cannot be read) ct_music_feed_end(music, gen). A later open makes this one stale.
	 */
	void (*open)(void *user, const char *uri, uint32_t position_ms, uint32_t gen);
	/* What the player's screen shows has changed: see ct_music_state_json() for its form. */
	void (*state)(void *user, const char *json);
	/* What goes to the room, to hear it here too (at the Music volume): stereo at 48 kHz, 960 frames each. */
	void (*audio)(void *user, const int16_t *pcm, size_t frames);
	/* A picture the state names by its hash: the cover of a friend's music while it plays to the room (hosting). */
	void (*blob)(void *user, const char *hash, const uint8_t *data, size_t size);
} ct_music_callbacks;

/*
 * A music player for a session we joined (after ct_session_start) or for sharing from this device
 * (after ct_host_start). Free it before the session or the host.
 */
ct_music *ct_music_new_guest(ct_session *session, const ct_music_callbacks *callbacks);
ct_music *ct_music_new_host(ct_host *host, const ct_music_callbacks *callbacks);
void ct_music_free(ct_music *music);

/* A song at the end of the list (its tags as known so far; ct_music_tags() later); its place in the list. */
int ct_music_add(ct_music *music, const char *uri, const char *title, const char *artist, const char *album, uint32_t duration_ms);
/*
 * A song's tags read later, for every entry of the list with this uri: the cover a square JPEG for
 * the room (at most 320x320 and 48 KB), or none.
 */
void ct_music_tags(ct_music *music, const char *uri, const char *title, const char *artist, const char *album, uint32_t duration_ms,
	const uint8_t *cover, size_t cover_size);
/* Plays the song at `index` now (our music becomes the room's, where we may). */
void ct_music_play(ct_music *music, int index);
/* The song at `index` right after the one that plays. */
void ct_music_play_next(ct_music *music, int index);
/* Pause, or play on (with nothing chosen yet, the first song). */
void ct_music_set_playing(ct_music *music, int on);
void ct_music_next(ct_music *music);
/* The start of this song, or the one before when it has only just begun. */
void ct_music_previous(ct_music *music);
void ct_music_seek(ct_music *music, uint32_t position_ms);
void ct_music_remove(ct_music *music, int index);
void ct_music_move(ct_music *music, int from, int to);
void ct_music_clear(ct_music *music);
void ct_music_set_shuffle(ct_music *music, int on);
/* A CT_MUSIC_REPEAT_*. */
void ct_music_set_repeat(ct_music *music, int mode);
/* Our music stops playing to the room ("Stop the music"); the list stays. */
void ct_music_stop(ct_music *music);
/*
 * Hosting: whether friends play, pause and skip our music ("Guests control the music") and play
 * music of their own to the room ("Guests play music to the room"); both off at first.
 */
void ct_music_set_guests(ct_music *music, int control, int play);

/*
 * The sound of the file opened for `gen`: 16-bit samples, interleaved, any rate and number of
 * channels (more than two: the first two). It plays in real time, so the app decodes only a little
 * ahead: 1 taken, there is room for more; 2 taken, enough is waiting now (wait a moment, then ask
 * again with `frames` 0, which only asks); 0 `gen` is stale: stop decoding. Never blocks.
 */
int ct_music_feed(ct_music *music, uint32_t gen, const int16_t *pcm, size_t frames, int channels, int rate);
/* The file opened for `gen` has ended (or could not be read): the next song follows. */
void ct_music_feed_end(ct_music *music, uint32_t gen);

/*
 * The player as JSON, into `out`; the length it needs:
 * {"host":bool,"on":bool (ours is the room's music),"playing","current" (-1 none),"track",
 *  "positionMs","durationMs","shuffle","repeat","list":[{"uri","title","artist","album","durationMs",
 *  "cover":bool}],"may":bool (we may play to the room now),"guestsControl","guestsPlay",
 *  "dj" (hosting: the slot of a friend whose music plays, 0 none),"djName","djNow":{"title","artist",
 *  "album","cover":hash,"playing","positionMs","durationMs"},"notice","noticeSeq"}
 */
size_t ct_music_state_json(ct_music *music, char *out, size_t size);
/* Where the song that plays is now, in ms (for the player's bar between states). */
uint32_t ct_music_position_ms(ct_music *music);

/* ------------------------------------------------------------------ the chat: emoji and link previews */

/*
 * :shortcodes: (any case) and a few faces typed as text become emoji, as in the desktop app's chat
 * and the page's (the page's own list, web/js/friends/chattext.js): into `out`; the length it needs.
 */
size_t ct_chat_emoji(const char *text, char *out, size_t size);
/*
 * Suggestions while typing: the text up to the caret ends in ":" and the start of a shortcode
 * (":sm"). JSON {"query":":sm","codes":[{"code":":smile:","emoji":"😄"}]} (at most eight; "query"
 * empty and no codes when there is nothing to suggest). Choosing one replaces the query's characters
 * before the caret (ASCII only) with the emoji.
 */
size_t ct_chat_shortcodes(const char *before_caret, char *out, size_t size);
/* The first http(s) link in a text, without the punctuation that ends a sentence; "" for none. */
size_t ct_chat_first_link(const char *text, char *out, size_t size);
/*
 * A link's preview is made by the writer's app only, once (the others never contact a site they did
 * not choose), as the desktop's: GET `fetch` (what this gives: the page, or for YouTube its oEmbed
 * answer), at most 512 KB of it within five seconds, without cookies, then ct_link_preview_read()
 * with what came. 0 when the link is not one to look at.
 */
int ct_link_preview_fetch(const char *link, char *fetch, size_t fetch_size);
/*
 * What came back for the preview of `link`: {"url","site","title","description","image"} into
 * `out` (image: the picture's address to fetch, "" for none; at most 4 MB of it, made into a JPEG
 * of at most 400x225 and 48 KB by the app). 0 when nothing is worth a preview.
 */
int ct_link_preview_read(const char *link, const char *content_type, const uint8_t *body, size_t body_size, char *out, size_t out_size);
/*
 * Writes in the chat, as the desktop's: the text's :shortcodes: and faces become emoji (as
 * ct_chat_emoji()), with a link's preview (url empty: none) and its picture (a JPEG of at most 48 KB,
 * or none; the blob callback gets it by the hash the message names), answering `reply_seq` (0:
 * nothing). Our number for the message (its "up" when it comes back), 0 if not sent.
 */
uint32_t ct_session_chat_embed(ct_session *session, const char *text, uint32_t reply_seq, const char *url, const char *site,
	const char *title, const char *description, const uint8_t *jpeg, size_t jpeg_size);
/*
 * The host writes in the chat, as above: its chat callback gets the message as everybody does
 * ({"seq","slot":0,"name","text","own":true,"reply","embed":{...}}) and its blob callback the picture.
 * The message's number, 0 if not sent.
 */
uint32_t ct_host_chat_embed(ct_host *host, const char *text, uint32_t reply_seq, const char *url, const char *site,
	const char *title, const char *description, const uint8_t *jpeg, size_t jpeg_size);

/* ------------------------------------------------------------------ the stream statistics' compact line */

/* What the compact line can show: the same bits as the desktop's Settings (StreamStats::Item). */
enum
{
	CT_STATS_SHOWN_FPS = 1u << 0,
	CT_STATS_ARRIVING_FPS = 1u << 1,
	CT_STATS_ROUND_TRIP = 1u << 2,
	CT_STATS_BITRATE = 1u << 3,
	CT_STATS_LOSS = 1u << 4,
	CT_STATS_FRAMES = 1u << 5,
	CT_STATS_DECODE = 1u << 6,
	CT_STATS_ENCODER = 1u << 7,
	/* What the line shows until the player chooses: frames shown, round trip, bit rate, loss. */
	CT_STATS_DEFAULT = (1u << 0) | (1u << 2) | (1u << 3) | (1u << 4)
};

/* The numbers of now; a negative one does not apply here (or is not known yet) and is left out. */
typedef struct ct_stats_values
{
	double shown_fps;
	double arriving_fps;
	double rtt_ms;
	double mbps;
	double loss_percent;
	int frames_lost;
	int frames_dropped;
	double decode_ms;
	double encode_ms;
} ct_stats_values;

/* The compact line ("60 fps · 3.2 ms · 18 Mbps · 0.2 % loss"): the chosen items that apply, in a fixed order. */
size_t ct_stats_line(const ct_stats_values *values, uint32_t items, char *out, size_t size);
/*
 * The items to choose from, with the desktop's words, for a settings page: JSON
 * [{"bit","title","text"}]; those with a bit in `skip` (what this app cannot measure) left out.
 */
size_t ct_stats_items(uint32_t skip, char *out, size_t size);

/* ------------------------------------------------------------------ hosting: turns, each their own, chat */

/*
 * One at a time (ct_host_set_mode 1), as the desktop's Who plays. The host's state then has
 * "control": {"policy" ("pickup" Whoever picks up, "host" You decide, "turns" Taking turns),
 * "holder" (who plays, 0 the host, -1 none),"next" (-1 nobody else can),"turnMs" (0 no clock),
 * "leftMs" (of the turn, as the state was made),"paused","mayPass","skipAbsent","hostTakesTurns",
 * "noSystemButtons","order":[slots]}, and "playable":[slots] (who may get control).
 * policy: 0 Whoever picks up, 1 You decide, 2 Taking turns.
 */
void ct_host_set_turn_policy(ct_host *host, int policy);
/* You decide: this player plays now (0: the host). Taking turns: it is their turn now. */
void ct_host_give_control(ct_host *host, int slot);
/* You decide: the player in control may hand it to somebody else, or back to the host. */
void ct_host_set_may_pass(ct_host *host, int allowed);
/* Taking turns: a turn's length in minutes (0: no clock, until it is passed on); the turn starts over. */
void ct_host_set_turn_minutes(ct_host *host, int minutes);
/* Taking turns: whether the host takes turns too, or only the friends. */
void ct_host_set_host_takes_turns(ct_host *host, int takes);
/* Taking turns: a turn passes on if its player presses nothing for a minute. */
void ct_host_set_skip_absent(ct_host *host, int skip);
/* Taking turns: the clock stands still, or goes on. */
void ct_host_pause_turns(ct_host *host, int paused);
/* Taking turns: the next player's turn begins now ("Next player"). */
void ct_host_next_turn(ct_host *host);
/* Taking turns: more time for this turn ("5 minutes"). */
void ct_host_extend_turn(ct_host *host, int minutes);
/* Taking turns: a player one place earlier (delta -1) or later (1) in the order. */
void ct_host_move_in_turns(ct_host *host, int slot, int delta);

/*
 * Each their own controller (ct_host_set_mode 3): only where the source takes several controllers,
 * a game computer (the state's "eachOwn" says whether it is offered); a PS5 or PS4 takes one. The
 * host is player 1; friends get players 2 to 4 as they come, the state's "playerNumbers":
 * {"<slot>":number} (a friend not in it watches). This gives a friend another player's number (the
 * two swap); 2 to 4.
 */
void ct_host_set_player_number(ct_host *host, int slot, int number);

/*
 * A game computer with SteamOS: friends switch it between Game Mode and Desktop Mode too, and use
 * Steam's own menus there ("Mode switch for guests"); off, only the host does, and while Steam's
 * menus have the input, only the host's controller reaches it. The state's "gc": {"mode" (0 none,
 * 1 Game Mode, 2 Desktop Mode),"switching","steamMenu","guestsSwitchModes"}. What friends do with it
 * comes as the state's "notice" (with "noticeSeq", which counts up with each).
 */
void ct_host_set_guests_switch_modes(ct_host *host, int on);

/*
 * The host's chat as the guests have it: answers (ct_host_chat_embed's reply_seq), reactions, read
 * marks and deleting one's own message for everybody. ct_callbacks marks then gets what changes,
 * in the form a guest's does.
 */
void ct_host_react(ct_host *host, uint32_t seq, const char *emoji, int on);
/* The host's own emote (a pack it owns, 0..7): to everybody, and to callbacks.emote at once. 0 sooner than a second after the last. */
int ct_host_emote(ct_host *host, const char *pack, int index);
/*
 * The host's controller emote wheel (as ct_session_set_emotes): ct_console_set_pad and ct_gc_set_pad apply it
 * while the console or the game computer is shared and friends are in the room.
 */
void ct_host_set_emotes(ct_host *host, const char *packs, const char *pack, int wheel);
void ct_host_chat_delete(ct_host *host, uint32_t seq);
void ct_host_chat_read(ct_host *host, uint32_t seq);

/* What each guest's line shows (the desktop's Settings › Stream statistics, "Each guest's line"). */
enum
{
	CT_GUEST_ROUTE = 1u << 0,
	CT_GUEST_ROUND_TRIP = 1u << 1,
	CT_GUEST_JITTER = 1u << 2,
	CT_GUEST_ARRIVING_FPS = 1u << 3,
	CT_GUEST_SHOWN_FPS = 1u << 4,
	CT_GUEST_FRAME_TIME = 1u << 5,
	CT_GUEST_BITRATE = 1u << 6,
	CT_GUEST_LOSS = 1u << 7,
	CT_GUEST_FRAMES = 1u << 8,
	CT_GUEST_DECODE = 1u << 9,
	/* Until the host chooses: route, round trip, arriving frame rate, loss. */
	CT_GUEST_DEFAULT = (1u << 0) | (1u << 1) | (1u << 3) | (1u << 7)
};

/*
 * Each guest's connection, as the desktop's statistics of its guests (cheap to ask every second):
 * JSON [{"slot","name","route" (0 direct, 1 relay, 2 browser, 3 browser via relay),"routeWord",
 * "video" (gets the picture),"reports" (its app says how the picture arrives),"rtt","jitter","fps"
 * (arriving),"shown","frameMs","worstMs","mbps","loss" (%),"lost","dropped","decode","fellBehind",
 * "health" (0 unknown, 1 good, 2 so-so, 3 bad: the dot by its name),"line" (the chosen `items`
 * after its name, as the desktop's line),"note" (what is missing and why, or ""),
 * "frameTimes":[ms]}]; -1 for a number not known. The length it needs.
 */
size_t ct_host_guest_stats_json(ct_host *host, uint32_t items, char *out, size_t size);
/* The items of a guest's line to choose from, with the desktop's words: [{"bit","title","text"}]. */
size_t ct_guest_stats_items(char *out, size_t size);

/* ------------------------------------------------------------------ the supporter's room link */

/*
 * A supporter's room link (docs/supporters.md): https://play.controltogether.com/r/<name>, one
 * address that always leads to the session its owner hosts. While hosting with a supporter key
 * (ct_host_set_supporter), this keeps the name pointing at this session (claiming it the first
 * time) and frees it at the end; `spelling` is the name with capitals as its owner likes them in
 * previews ("" for none). The state's "roomLink" is the link while it leads here, "roomLinkProblem"
 * why it does not. "" for no room link.
 */
void ct_host_set_room_link(ct_host *host, const char *name, const char *spelling);
/*
 * The room link's name in a text, as the desktop and the page read one ("…/r/name", "r/name",
 * "…#r=name"; any case), into `out` in small letters; "" when it is none. The length it needs.
 */
size_t ct_room_link_name(const char *text, char *out, size_t size);
/* Whether `name` is one a room link can have (3 to 24 of a-z, 0-9 and -). */
int ct_room_link_valid(const char *name);
/* The room link for a name ("https://play.controltogether.com/r/name"). The length it needs. */
size_t ct_room_link_url(const char *name, char *out, size_t size);
/* Where the room links are asked ("https://gamernova.net/api/psrpt_links.php"). The length it needs. */
size_t ct_room_links_server(char *out, size_t size);

/* ------------------------------------------------------------------ a streamer's viewer queue (docs/viewer-queue.md) */

/*
 * A streamer's viewers line up and play in turns, as the desktop app's Viewer queue: the viewers wait
 * outside the room on the queue server (psrpt_queue.php next to the meeting point), only who plays comes
 * in, through the streamer's relay, with a one-time ticket. The streamer's side runs here (coplay's
 * ViewerQueue, synced with the server about every two seconds through callbacks.http_post on a thread
 * of its own); the viewer's waiting (join, poll, leave on the queue server) is the app's.
 *
 * A guest: the one-time ticket a streamer's viewer queue gave us (its "ticket" when called), before
 * ct_session_connect. A ticket this host does not hold (any more) is refused.
 */
void ct_session_set_ticket(ct_session *session, const char *ticket);

/*
 * The host: the viewer queue on or off, after ct_host_start. On only with a relay (the state's queue
 * "allowed"); off ends every turn, and the room gets a new invite, which who is in is handed
 * and the state's "notice" tells of. While it is on, nobody without a ticket gets in by themselves
 * (they knock), and the room link leads to the queue instead of the room. This and the queue's other
 * calls never wait: the queue's thread does them in turn, and the state callback says it a moment later.
 *
 * The host's state then has "queue": {"on","id","link" (the room link while it leads here, else the
 * page's https://…/#q=<id>; "" while off without a room link),"roomLink" (bool),"error","reached",
 * "seats","turnMinutes","subscribersFirst","skipAbsent","twitchOnly","open","mic","camera","chat",
 * "round","roundStartedAgo","roundLeft" (ms),"playing":[entry],"line":[entry],"allowed","why",
 * "seatsMost"}; an entry {"id","name","code","kind" ("browser","app","phone"),"ready","twitch","sub",
 * "vip","mod","state" ("wait","next","called","playing","missed","done","removed"),"place" (from 1
 * in line),"slot" (in the room, 0 not),"away","since" (ms since called),"mic","camera","chat",
 * "ownMic","ownCamera","ownChat" (changed for this one)}. Each player has "camBlocked",
 * "chatBlocked" and "fromQueue".
 */
void ct_host_queue_on(ct_host *host, int on);
/*
 * How it works, any of {"seats":2,"turnMinutes":0,"subscribersFirst":true,"skipAbsent":true,"twitchOnly":false,
 * "open":true,"mic":false,"camera":false,"chat":true} (JSON). The app keeps them in its settings and gives them
 * again before ct_host_queue_on.
 */
void ct_host_queue_set(ct_host *host, const char *json);
/* Round over: everybody from the queue leaves ("Your turn is over"), the next ones are called. */
void ct_host_queue_round_over(ct_host *host);
/* Keep them a round: the round starts again with the same players (its clock too). */
void ct_host_queue_keep_round(ct_host *host);
/* Takes a viewer out of the line, or ends its turn. */
void ct_host_queue_remove(ct_host *host, const char *entry);
/* What one viewer may use: which 0 microphone, 1 webcam, 2 chat. */
void ct_host_queue_own(ct_host *host, const char *entry, int which, int on);
/*
 * One of the stream's chats is read here (live.html's {type:'queue-chat', reads, twitch}): the pages then show
 * viewers "!join CODE"; twitch_login is the streamer's channel there, "" none.
 */
void ct_host_queue_chat(ct_host *host, const char *twitch_login, int reads);
/*
 * A viewer typed "!join CODE" in one of them (live.html's {type:'queue-join', "code","account","login","name",
 * "badges":["sub","vip","mod","broadcaster"]}, passed on as it is): that place in line gets that account's name.
 */
void ct_host_queue_join(ct_host *host, const char *json);
/*
 * In every room (the player menu): this guest's webcam / chat passed on, or not ("Webcam off for
 * everybody", "Chat off for them"). The guest is told (its state's "rights") and keeps them off.
 */
void ct_host_set_cam_blocked(ct_host *host, int slot, int blocked);
void ct_host_set_chat_blocked(ct_host *host, int slot, int blocked);

/*
 * A guest runs the queue (docs/viewer-queue.md, "A guest runs the queue", from 1.4.2): a friend in the room
 * who streams the game on their own channel runs this host's viewer queue for their stream. The host lets
 * the guest in `slot` run it (the player menu's "Let <name> run the viewer queue"), 0 takes it back ("Take
 * the viewer queue back", the queue's "Take it back"). Only a guest of an app (not of a web browser: it
 * cannot go live) and not a viewer who came from the queue itself; anything else is refused. That guest's
 * app shows the queue's window and puts its card on its stream; its presses come back here and act as the
 * host's own (on and off, how it works, Round over, Keep them a round, out, each one's rights, "!join CODE"
 * proven from its stream's chats). This host keeps everything that must stay here: the
 * queue server, the tickets, letting viewers in through the relay, the rights. While a guest runs it, the
 * queue's word names that guest (and its Twitch login, whose chat it reads), and the state goes to that
 * guest at every change and every second. It ends by itself when that guest leaves: everybody in line keeps
 * their place. The host may still press everything itself.
 *
 * The host's state then has each player's "runsQueue", and the queue's "managerSlot" (0 none) and
 * "managerName", with "chatRead" (a chat is read for "!join", that guest's or ours); its "notice" says when it was handed over, taken back, or the guest left.
 */
void ct_host_queue_manager(ct_host *host, int slot);

/*
 * The guest the host lets run its queue: the session's state has "queueManager" (the slot of the guest
 * that runs the host's queue, 0 the host itself) and each player's "runsQueue"; while that is us, also
 * "queue": the host's queue as its window shows it, the keys of the host's own state's "queue" (ct_host_queue_on)
 * with "lineCount" (the line is cut to 100), "timed" (the round has a clock), "chatOf" (that guest's Twitch
 * channel, "" none), "chatRead" (one of its stream's chats is read for "!join"), "remote": true and "hostName"; its clocks ("roundStartedAgo", "roundLeft", each
 * entry's "since") counted on to when the state was made (the app counts on from there, as with the host's).
 * The console callback says {"event":"notice","text":…} when the host lets us run it, and when it no longer does.
 *
 * These press the host's queue's keys, as ct_host_queue_* the host's own: they go to the host, which does
 * them a moment later (the state says it). Nothing happens while we do not run it.
 */
void ct_session_queue_on(ct_session *session, int on);
/* Any of the settings of ct_host_queue_set (JSON); the others stay as the state says them. */
void ct_session_queue_set(ct_session *session, const char *json);
void ct_session_queue_round_over(ct_session *session);
void ct_session_queue_keep_round(ct_session *session);
void ct_session_queue_remove(ct_session *session, const char *entry);
/* What one viewer may use: which 0 microphone, 1 webcam, 2 chat. */
void ct_session_queue_own(ct_session *session, const char *entry, int which, int on);
/* As ct_host_queue_chat and ct_host_queue_join, for the stream of the guest that runs the queue. */
void ct_session_queue_chat(ct_session *session, const char *twitch_login, int reads);
void ct_session_queue_join(ct_session *session, const char *json);
/* ------------------------------------------------------------------ the settings' servers, recent sessions, the TV, the Jam */

/* The servers the settings name, as the desktop's Network & invites › Servers. */
enum
{
	CT_SERVER_MEET = 0,  /* the meeting point */
	CT_SERVER_ROOMS = 1, /* the list of public rooms, and room codes */
	CT_SERVER_PAGE = 2   /* the page friends without the app open */
};
/*
 * The address a setting stands for: "" the project's own (its address into `out`), "off" none (an
 * empty `out`; not for CT_SERVER_PAGE), or one's own as typed ("example.org/meet.php" gets https://
 * in front). 0 when the setting is no address of that kind: the list of rooms has to be https://,
 * except on this device (http://localhost or 127.0.0.1), as the desktop's.
 */
int ct_server_url(int kind, const char *setting, char *out, size_t out_size);
/*
 * Before ct_host_start, after ct_host_set_network: one's own servers instead of the project's, as
 * the settings keep them (ct_server_url: "" the project's; "off" for `rooms`: no list of public
 * rooms and no room code). The invites carry one's own meeting point, so friends' apps find it there.
 * 0 when one of them is no address (the others are taken).
 */
int ct_host_set_servers(ct_host *host, const char *meet, const char *rooms, const char *page);
/*
 * Whether the host of a session joined before is sharing it now (Recent sessions' "Open now"): one
 * quiet look at the meeting point its invite names, as a guest that leaves no note (the host learns
 * nothing of it). Through callbacks->http_post; blocks as long as that does, so not on the main
 * thread. 1 open now, 2 not open right now, 0 unknown (no answer, or not an invite).
 */
int ct_recent_look(const char *invite, const ct_callbacks *callbacks);
/*
 * "With my controller only" (I play on the TV, in front of the host's screen): no picture, sound or
 * music come; the controller plays as ever, the voices and webcams as chosen (as the desktop's).
 * The same as ct_session_set_picture_and_sound(session, !on) (ctguest.h), also while joined.
 */
void ct_session_set_controller_only(ct_session *session, int on);
/* The co-play protocol's version: a public room's "proto" in the list has to be the same to be joined. */
int ct_protocol_version(void);
/* Whether `link` is a Spotify Jam's link that a room carries (https://open.spotify.com/… or https://spotify.link/…). */
int ct_jam_check(const char *link);
/* Hosting, after ct_host_start: one's Spotify Jam for the room ("" none): friends get Join the Jam. 0 when it is no Jam's link. */
int ct_host_set_jam(ct_host *host, const char *link);
/*
 * Hosting: another app's sound as the room's music (the desktop's "a program's sound"), instead of
 * the list: `title` (the app) and `artist` (what it plays, or "") for the room, its sound pushed as
 * it plays (any rate, interleaved, in real time; what comes faster than real time is dropped).
 * ct_music_play() or ct_music_stop() ends it; "program" in the player's state names it meanwhile.
 * Its sound is not handed back to the audio callback: that app plays it here already.
 */
void ct_music_program(ct_music *music, const char *title, const char *artist);
void ct_music_program_feed(ct_music *music, const int16_t *pcm, size_t frames, int channels, int rate);

#ifdef __cplusplus
}
#endif

#endif /* CTROOM_H */
