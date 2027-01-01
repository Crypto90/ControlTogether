/* SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL */

/*
 * ControlTogether on phones, tablets and TVs: the part they share. A guest of a co-play session
 * (coplay::Client) behind a plain C interface, which the Android app reaches through JNI and the
 * iOS app from Swift. It joins with an invite link, hands out the picture as it arrives (H.264 or
 * H.265, Annex B: the app decodes it with the system's decoder), the sound already decoded from
 * Opus, the session's state and the chat as JSON, and takes the controller.
 *
 * Every callback comes from a thread of the library, never the app's main thread, in the order
 * things arrived; buffers are valid only during the call.
 */

#ifndef CTMOBILE_H
#define CTMOBILE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct ct_session ct_session;

/* Buttons in ct_pad.buttons: the same bits as the desktop app's (coplay::PadButton). */
enum
{
	CT_BUTTON_CROSS = 1u << 0,
	CT_BUTTON_CIRCLE = 1u << 1,
	CT_BUTTON_SQUARE = 1u << 2,
	CT_BUTTON_TRIANGLE = 1u << 3,
	CT_BUTTON_DPAD_LEFT = 1u << 4,
	CT_BUTTON_DPAD_RIGHT = 1u << 5,
	CT_BUTTON_DPAD_UP = 1u << 6,
	CT_BUTTON_DPAD_DOWN = 1u << 7,
	CT_BUTTON_L1 = 1u << 8,
	CT_BUTTON_R1 = 1u << 9,
	CT_BUTTON_L3 = 1u << 10,
	CT_BUTTON_R3 = 1u << 11,
	CT_BUTTON_OPTIONS = 1u << 12,
	CT_BUTTON_SHARE = 1u << 13,
	CT_BUTTON_TOUCHPAD = 1u << 14,
	CT_BUTTON_PS = 1u << 15
};

/* The controller in hand, as the others see it. */
enum
{
	CT_CONTROLLER_NONE = 0,
	CT_CONTROLLER_DUALSENSE = 1,
	CT_CONTROLLER_XBOX = 2,
	CT_CONTROLLER_OTHER = 3,
	CT_CONTROLLER_DUALSHOCK4 = 4
};

/* The picture's codec (ct_callbacks.video_config). */
enum
{
	CT_CODEC_H264 = 0,
	CT_CODEC_H265 = 1,
	CT_CODEC_H265_HDR = 2
};

/* Which sound (ct_callbacks.audio): each its own player, so that they never wait for each other. */
enum
{
	CT_STREAM_GAME = 0,
	CT_STREAM_MUSIC = 1,
	/* A player's voice: CT_STREAM_VOICE + their slot */
	CT_STREAM_VOICE = 16
};

/* Why a session ended (ct_callbacks.ended). */
enum
{
	CT_END_HOST_ENDED = 0,
	CT_END_REMOVED = 1,
	CT_END_LOST = 2,
	/* The host lost its console and gets it back: joining again works in a moment. */
	CT_END_HOST_RECONNECTING = 3,
	/*
	 * We came from a streamer's viewer queue and our turn is over (coplay's DisconnectReason::TurnOver,
	 * docs/viewer-queue.md): "Your turn is over. Thanks for playing!" with "Get in line again" (back
	 * into the same queue), never joining again by itself.
	 */
	CT_END_TURN_OVER = 4
};

typedef struct ct_pad
{
	uint32_t buttons;
	uint8_t l2, r2; /* 0..255 */
	int16_t left_x, left_y, right_x, right_y; /* -32768..32767, y down */
} ct_pad;

typedef struct ct_callbacks
{
	void *user;
	/*
	 * One POST to the meeting point, which finds a host behind a router without a forwarded
	 * port: `body` is a form (application/x-www-form-urlencoded). The answer goes to
	 * ct_http_answer(answer, ...). Return 1 when an answer came (with any status), 0 when none
	 * did. May be null: then only the address in the invite is tried.
	 */
	int (*http_post)(void *user, void *answer, const char *url, const char *body, uint32_t timeout_ms);
	/* The host lets guests in by hand: we wait for it (ct_session_connect goes on waiting). */
	void (*waiting)(void *user);
	/* The session's state, whenever it changes: see ct_session_state_json() for its form. */
	void (*state)(void *user, const char *json);
	/* Parameter sets (SPS/PPS, VPS too for H.265), before the first frame that needs them. */
	void (*video_config)(void *user, int codec, int width, int height, const uint8_t *data, size_t size);
	/* One whole frame, Annex B, in order. `key`: a key frame. */
	void (*video_frame)(void *user, const uint8_t *data, size_t size, int key, uint32_t frame_seq);
	/* Sound, decoded: the game's, the room's music, or a player's voice (a CT_STREAM_*), interleaved 16-bit samples. */
	void (*audio)(void *user, int stream, const int16_t *pcm, size_t frames, int channels, int rate);
	/* A chat message, ours included once the host has it: {"seq","up","slot","name","text","time","own"}. */
	void (*chat)(void *user, const char *json);
	/* Rumble for the controller in hand, 0..255 each. */
	void (*rumble)(void *user, int left, int right);
	/*
	 * A picture the state or the chat names by its hash ("avatar" of a player, "image" of a link
	 * preview) has arrived: an image file's bytes (JPEG or PNG), to keep by its hash.
	 */
	void (*blob)(void *user, const char *hash, const uint8_t *data, size_t size);
	/*
	 * Who read how far, the reactions and the deleted messages, whenever they change:
	 * {"read":{"<slot>":seq},"reactions":{"<seq>":{"<emoji>":[slots]}},"deleted":[seq]}
	 */
	void (*marks)(void *user, const char *json);
	/* A player's webcam: one whole picture (JPEG). */
	void (*cam)(void *user, int slot, const uint8_t *jpeg, size_t size);
	/*
	 * The room's music, every two seconds while there is some and at each change:
	 * {"kind":0 none|1 a program|2 files,"playing","track","positionMs","durationMs","title","artist",
	 *  "album","cover":hash,"index","count","guestsControl","guestsPlay","dj":slot,"jam":link,
	 *  "list":[{"title","artist","durationMs"}],"listTotal","listId"}
	 * (the cover arrives as a blob; the list where the host lets guests choose).
	 */
	void (*music)(void *user, const char *json);
	/*
	 * What everybody presses and what the console gets out of it, while asked for
	 * (ct_session_want_inputs()): {"combined":{"buttons","l2","r2","lx","ly","rx","ry"},
	 * "players":[{"slot",...the same}]}, for the display on the game picture.
	 */
	void (*inputs)(void *user, const char *json);
	/*
	 * One's own console (ct_console_*) says something: as JSON with "event" one of
	 * "connected", "pin" ({"incorrect"}: it wants its login PIN, ct_console_login_pin()),
	 * "nickname" ({"name"}), "led" ({"rgb":[r,g,b]}), "player" ({"index"}),
	 * "triggers" ({"typeLeft","typeRight","left":[10],"right":[10]}: the DualSense's
	 * adaptive triggers), "intensity" ({"kind":"haptics"|"triggers","value"}: the console's
	 * setting, 0 off, 1 strong, 2 medium, 3 weak), "quit" ({"reason","error"}). A guest hears
	 * "led", "player", "triggers" and "intensity" of the host's console too.
	 */
	void (*console)(void *user, const char *json);
	/* The session ended by itself (not after ct_session_free): a CT_END_*. */
	void (*ended)(void *user, int reason);
	/*
	 * Sharing this device's own screen (ct_host_share_device): a friend needs a key frame, so the
	 * next frame the app's encoder makes should be one.
	 */
	void (*keyframe)(void *user);
	/*
	 * Sharing this device: a friend the host lets touch it (ct_host_set_desktop) points at the shared
	 * picture: x, y 0..65535 from its top left, buttons (1 left, 2 right) held now, the wheel moved by
	 * wheel_y (1/120 notches, up positive) since the last; `gone`: they let go of everything.
	 */
	void (*pointer)(void *user, int slot, int buttons, int x, int y, int wheel_y, int gone);
	/*
	 * The DualSense's haptics as the console plays them (what drives its two actuators, as the
	 * desktop app plays them on the controller's channels 3 and 4): 16-bit samples, interleaved
	 * left hand and right hand, at `rate` (3000), about 10 ms at a time as they come. One's own PS5
	 * sends them, and a host whose console does (the session asks for them when this is set).
	 */
	void (*haptics)(void *user, const int16_t *pcm, size_t frames, int rate);
	/*
	 * Sharing (ct_host_*): something in the room the app tells about or acts on, as JSON with "event":
	 * "knock" ({"id","name","web","more"}: somebody waits to be let in, ct_host_admit, and so many more
	 * came with them; every few seconds at most), "wake" ({"slot","name"}:
	 * a friend asks to wake the sleeping console, ct_host_set_guests_may_wake), "sleep" ({"slot","name"}:
	 * the last friend out put the console or game computer to rest, ct_host_set_guests_may_sleep; done
	 * already: the console's session ends by itself).
	 */
	void (*host_event)(void *user, const char *json);
	/*
	 * Emotes (coplay protocol.h; what they look like: web/js/emotemotion.js), as JSON: somebody's, ours
	 * too, {"slot","id","pack","index","mine"} (ctHud.emote); and the controller's wheel while Create is
	 * held (ct_emote_pad), {"wheel":{"shown","pack","lit","litAgo","more"}} (ctHud.emoteWheel).
	 * And somebody else saved a clip of the session, {"clip":{"slot","seconds"}} (ctHud.emote too);
	 * {"keep":true}: the right stick pressed while Create is held, the player's own Save clip (ctclip.h).
	 */
	void (*emote)(void *user, const char *json);
	/*
	 * Somebody answered who did not show that they made the invite, which names its host
	 * (docs/host-proof.md): "Still looking for your host". ct_session_connect goes on looking.
	 */
	void (*looking)(void *user);
} ct_callbacks;

/* For http_post: the meeting point's answer. */
void ct_http_answer(void *answer, int status, const char *body, size_t size);

/*
 * Whether `text` is an invite: "controltogether://…" (or the old "psrpt://…"), or the link for
 * web browsers ("https://…#…"). Fills what the link says about its host (may be empty) when 1.
 */
int ct_invite_read(const char *text, char *host_name, size_t host_name_size, char *console, size_t console_size);

/*
 * A session that is not connected yet. `player_id`: random and the same for this installation
 * (the host gives a player their place back after a drop). Null and a reason in `error` if the
 * invite is not one.
 */
ct_session *ct_session_new(const char *invite, const char *name, uint64_t player_id, int controller,
	const ct_callbacks *callbacks, char *error, size_t error_size);

/*
 * Network & invites, as the desktop's settings (before ct_session_connect()): meet 0 finds hosts
 * only at the invite's address (no meeting point); stun "" the default servers, "off" none, or
 * "host[:port]" one of one's own. 0 when the server is not one.
 */
int ct_session_set_network(ct_session *session, int meet, const char *stun);

/* Whether `stun` is one the above takes ("", "off", or "host[:port]"): for a settings page. */
int ct_stun_check(const char *stun);

/* The kinds of a controller look (docs/controller-skins.md). */
enum
{
	CT_LOOK_NONE = 0,
	CT_LOOK_COLOUR = 1,
	CT_LOOK_SKIN = 2,
	CT_LOOK_COLOURS = 3
};

/*
 * How our controller looks to everybody, before ct_session_connect(): a free colour by its name
 * (the PS5's, and for CT_LOOK_COLOURS the PS4's and the Xbox's of their own, "" for the nearest),
 * or a skin: its signed file, which the host fetches from us and checks. 0 if the colour is not one.
 */
int ct_session_set_look(ct_session *session, int kind, const char *colour, const char *colour_ds4, const char *colour_xb,
	const uint8_t *skin, size_t skin_size);

/*
 * That we support the project, before ct_session_connect(): of the proofs the looks server gave (one
 * per line, "psrpt-o1.…"; ct_proof_request() asks for them with the supporter key), the supporter's
 * proof valid now for this installation, signed for the Hello with its key (`seed`, 32 bytes); the host
 * shows a heart next to our name. 1 if there is one, else 0. Never the supporter key itself: it opens
 * the project's relay, room links and looks, and a host is just another player (docs/supporters.md).
 */
int ct_session_set_supporter_proof(ct_session *session, const char *proofs, const uint8_t seed[32]);

/*
 * With a bought skin, before ct_session_connect(): the proof that this installation bought it and
 * the installation's own key (32 bytes), which signs the Hello for it.
 */
void ct_session_set_ownership(ct_session *session, const char *proof, const uint8_t installation_key[32]);

/*
 * Whether a controller skin's file (a player's, as a blob; or one of ours) is the project's: signed
 * with its content key and well-formed. Only checked skins are drawn.
 */
int ct_skin_check(const uint8_t *data, size_t size);

/*
 * Whether a premium emote pack's file (from the looks server, server/looks/README.md "Emote packs") is
 * the project's: signed with the same content key and well-formed (coplay/emotepack.h). The display
 * reads only checked packs (ctHud.emotePack).
 */
int ct_emote_pack_check(const uint8_t *data, size_t size);
/**
 * A look's emote pack (its file's data, docs/emotes.md): its eight emotes' ids and their feelings ("gg", "laugh",
 * "cheer", "surprise" or empty), each comma-separated, so that the packs you may send (ct_emote_packs), the
 * names of what arrives and your game night know it. Hand it over for each pack file the app keeps, once
 * checked (ct_emote_pack_check). 1 if taken.
 */
int ct_emote_pack_data(const char *pack, const char *emotes, const char *feelings);

/*
 * Whether a premium entrance's file (from the looks server, server/looks/README.md "Entrances") is the
 * project's: signed with the same content key and well-formed (coplay/emotepack.h "PSEN"). The display
 * plays only checked entrances (ctHud.entrance).
 */
int ct_entrance_check(const uint8_t *data, size_t size);

/*
 * Whether a nameplate's pictures file (what decorates its ring, from the looks server: server/looks/
 * README.md "Nameplates") is the project's: signed with the same content key and well-formed
 * (coplay/nameplateart.h). The displays read only checked files (web/js/platesart.js
 * addCheckedPlateArt).
 */
int ct_plate_art_check(const uint8_t *data, size_t size);

/*
 * A supporter key as typed: 1 if it is valid now (`until` its end, Unix seconds), else 0 and in
 * `why` what is wrong with it, in words for people (docs/supporters.md).
 */
int ct_supporter_check(const char *key, int64_t *until, char *why, size_t why_size);

/*
 * This installation's own key (docs/controller-skins.md, "Ownership"): a new one into `seed` (kept
 * by the app, never shown), and its public half as the looks server and the proofs name it
 * (base64url, 43 characters).
 */
int ct_installation_new(uint8_t seed[32], char *public_text, size_t public_size);
int ct_installation_public(const uint8_t seed[32], char *public_text, size_t public_size);

/*
 * Of the proofs the looks server gave (one per line, "psrpt-o1.…"), the one valid now for this
 * installation and the skin `skin_id`: into `out`, 1; or 0 if there is none.
 */
int ct_proof_pick(const char *proofs, const uint8_t seed[32], const char *skin_id, char *out, size_t out_size);
/*
 * Nameplates (docs/controller-skins.md "Nameplates"): a frame round a player's picture and their name
 * in its colours, which friends and everybody in a session see. The ids, comma-separated, in their
 * order (coplay/nameplates.h; drawn by the page's web/js/nameplates.js).
 */
const char *ct_nameplate_ids(void);
/*
 * Bring your friends (docs/friends.md): this installation's word that it played 20 minutes with the
 * one whose invite code `r` is ("psrpt-vouch1 <r>", signed with its key `seed`), for the looks
 * server's action=vouch: its public key and the signature, base64url. 0 for a malformed code.
 */
int ct_vouch_sign(const uint8_t seed[32], const char *r, char *inst, size_t inst_size, char *sig, size_t sig_size);
/*
 * Whether this installation owns nameplate `id`: a proof for "plate:<id>" valid now among `proofs`
 * (one per line), for this installation (`seed`); a supporter owns every one (the app knows that).
 */
int ct_plate_owned(const char *id, const char *proofs, const uint8_t seed[32]);
/*
 * Our nameplate, before ct_session_connect(): its id ("" for none), with the proofs the looks server
 * gave and this installation's key (`seed`): its proof goes into the Hello, signed with the key, and
 * everybody sees it once the host has checked it. A supporter's (ct_session_set_supporter_proof()
 * first) needs none. 0 if there is neither: then none is sent.
 */
int ct_session_set_plate(ct_session *session, const char *id, const char *proofs, const uint8_t seed[32]);
/*
 * Entrances (docs/entrances.md): how one arrives over the game picture when one comes into a session,
 * which everybody already in it sees. Whether this installation owns entrance `id`: a proof for
 * "entrance:<id>" valid now among `proofs` (one per line), for this installation (`seed`); a supporter
 * owns every one but Kindred (the app knows that). Pop in ("hello") is everybody's and never worn.
 */
int ct_entrance_owned(const char *id, const char *proofs, const uint8_t seed[32]);
/*
 * Our entrance, before ct_session_connect(): its id ("" for Pop in), with the proofs the looks server
 * gave and this installation's key (`seed`), as ct_session_set_plate(); it leaves the nameplate as it
 * is. A supporter's (ct_session_set_supporter_proof() first) needs none, but Kindred's. 0 if there is
 * neither: then none is sent, and one arrives in Pop in.
 */
int ct_session_set_entrance(ct_session *session, const char *id, const char *proofs, const uint8_t seed[32]);

/*
 * The proofs to keep after the looks server answered action=proof (or another action that brings
 * proofs): `fresh` (one per line) as they came, and a supporter's proof of `kept` (one per line) that
 * is still valid when `fresh` has none, for an answer to a request without the key. Into `out`, one
 * per line; 1, or 0 if it does not fit.
 */
int ct_proofs_merge(const char *kept, const char *fresh, char *out, size_t out_size);

/*
 * Mouse and keyboard to the host's computer, where the host lets this player ("keyMouse" of a
 * player in the state) or lets this guest control its computer (remote desktop, "desktop" in the
 * state): buttons (1 left, 2 right, 4 middle), the movement's and the wheel's running totals
 * (the wheel in 1/120 notches), the keys held as USB HID usages (at most 16); with `absolute` the
 * pointer at x, y (0..65535 over the picture from its top left) instead of a movement.
 */
void ct_session_key_mouse(ct_session *session, int buttons, int move_x, int move_y, int wheel_y, int wheel_x,
	const uint8_t *keys, size_t key_count, int absolute, int x, int y);

/* Whether to get everybody's inputs (the inputs callback), for the display on the game picture. */
void ct_session_want_inputs(ct_session *session, int on);
/*
 * Your game night (ct_night_*) counts everybody's presses: the host sends everybody's inputs for as long
 * as the night runs, from the start (before ct_session_connect() too), as the page and the desktop ask
 * for them; the inputs callback still comes only with ct_session_want_inputs().
 */
void ct_session_night_inputs(ct_session *session, int on);

/* Our picture for the others (an image file, at most 48 KB); before ct_session_connect(). */
void ct_session_set_avatar(ct_session *session, const uint8_t *data, size_t size);

/* Finds the host and joins; blocks for seconds (longer while the host decides). 1 when in. */
int ct_session_connect(ct_session *session, char *error, size_t error_size);
/* From another thread: ct_session_connect() gives up at once. */
void ct_session_cancel(ct_session *session);
/* Starts receiving; once, after a successful connect. */
void ct_session_start(ct_session *session);

void ct_session_set_pad(ct_session *session, const ct_pad *pad);
void ct_session_set_controller(ct_session *session, int controller);
/* 0..100, or -1 unknown, or 200 on a cable. */
void ct_session_set_battery(ct_session *session, int battery);
/*
 * The voice chat: our microphone is open (and maybe muted), as the others see it. While open and not
 * muted, ct_session_mic() takes what it hears: mono 16-bit samples at any rate, sent as Opus at 48 kHz
 * in 20 ms frames, as the desktop app's.
 */
void ct_session_set_mic(ct_session *session, int open, int muted);
void ct_session_mic(ct_session *session, const int16_t *pcm, size_t frames, int rate);

/* Which picture: 0 the host decides (Auto), 1 the original, 2 the smaller one. */
void ct_session_set_picture(ct_session *session, int choice);
/* One at a time, while it is ours: hand the controller to a player (0: back to the host), or end our turn. */
void ct_session_pass_control(ct_session *session, int slot);
void ct_session_end_turn(ct_session *session);
/* A game computer: ask for Game Mode (1) or Desktop Mode (2), where the host lets guests. */
void ct_session_switch_mode(ct_session *session, int mode);

/* Our webcam on or off, as the others see it; while on, ct_session_cam() sends its pictures (JPEG). */
void ct_session_set_camera(ct_session *session, int on);
void ct_session_cam(ct_session *session, const uint8_t *jpeg, size_t size);
/*
 * A control of the room's music, where the host lets guests: 1 play, 2 pause, 3 next, 4 previous,
 * 5 seek (to position_ms), 6 play the song of the host's list at place `track` (from 0), 7 put it
 * next. `track` is the music's "track" for 3, 4 and 5.
 */
void ct_session_music(ct_session *session, int action, uint32_t track, uint32_t position_ms);

/* Writes in the chat; our number for the message (its "up" when it comes back), 0 if not sent. */
uint32_t ct_session_chat(ct_session *session, const char *text);
/* An answer to a message (its "seq"). */
uint32_t ct_session_chat_reply(ct_session *session, const char *text, uint32_t reply_seq);
/* Our reaction to a message, given (on = 1) or taken back. */
void ct_session_react(ct_session *session, uint32_t seq, const char *emoji, int on);

/*
 * Emotes. The packs this installation may send, as JSON ["free", ...] in the packs' order: the free
 * one, those it has a proof of ("emote:<pack>", of the installation of `seed`), every one with a
 * supporter's proof valid now (`proofs`: one per line, as ct_session_set_supporter_proof takes them).
 */
size_t ct_emote_packs(const char *proofs, const uint8_t seed[32], char *out, size_t size);
/*
 * Before ct_session_connect(): the proofs of the packs bought, and the installation's key that signs an
 * emote of one for the session (a supporter needs none: the Hello's proof says it).
 */
void ct_session_set_emote_proofs(ct_session *session, const char *proofs, const uint8_t seed[32]);
/* Our emote (a pack, 0..7): to everybody, and to callbacks.emote at once. 0 sooner than a second after the last. */
int ct_session_emote(ct_session *session, const char *pack, int index);
/*
 * The controller's emote wheel for this session (any time): the packs we may send (ct_emote_packs, as
 * "free,neon"), the one chosen last, and whether Create held opens the wheel at all (the app's setting).
 * ct_session_set_pad then applies it (ct_emote_pad); a pack chosen on the wheel comes as
 * callbacks.emote {"chosen":"<pack>"}, for the app to keep.
 */
void ct_session_set_emotes(ct_session *session, const char *packs, const char *pack, int wheel);
/*
 * The controller's emote wheel, on each pad before it goes to the game (ct_session_set_pad, ct_console_set_pad,
 * ct_gc_set_pad): in a session with others (`active`, and the wheel switched on), Create (Share, View) held
 * shows the wheel, and it and what is pressed with it stay out of the game: the D-pad sends emotes 1 to 4
 * (up, right, down, left), the face buttons 5 to 8 (Triangle, Circle, Cross, Square), L1 and R1 switch packs.
 * Let go without an emote, the game gets a short press of Create. Through `session` (a guest) or `host`
 * (sharing), whichever is not null; `packs` the packs we may send, comma-separated; `pack` the one chosen
 * last; `chosen` gets the one chosen on the wheel, else "". Changes `pad` in place.
 */
void ct_emote_pad(ct_session *session, struct ct_host *host, ct_pad *pad, int active, const char *packs, const char *pack, char *chosen,
	size_t chosen_size);
/* Deletes one of our messages for everybody. */
void ct_session_chat_delete(ct_session *session, uint32_t seq);
/* We have read up to this message (its "seq"). */
void ct_session_chat_read(ct_session *session, uint32_t seq);
/* Asks the host for a key frame: the picture's decoder starts anew (back from the background). */
void ct_session_request_keyframe(ct_session *session);
/* Asks the host to wake its sleeping console, where it lets us. */
void ct_session_wake(ct_session *session);

/*
 * The state as JSON, as the state callback gets it, into `out`; the length it needs. It has
 * "rights":{"camera","chat","queue"}: what the host lets us do (false: our webcam's pictures and what
 * we write go to nobody, so the app keeps the webcam off and the chat closed to us), and whether we
 * came from a streamer's viewer queue (ct_session_set_ticket).
 */
size_t ct_session_state_json(ct_session *session, char *out, size_t size);
/*
 * Numbers for the statistics: {"rtt","fps","kbps","lost","recovered","loss","weak"}; the length it
 * needs. "weak": the "Weak connection" note shows now, by the rule of the desktop and the page
 * (coplay/weaknote.h: over the last ten seconds more lost on the way than ct_set_weak_warning's
 * share, and frames lost for it; then three seconds more). Call it about once a second.
 */
size_t ct_session_stats_json(ct_session *session, char *out, size_t size);

/*
 * Settings › Sound & Wi-Fi › "Warn about weak Wi-Fi" (per cent, 0 to 100; the desktop's default 3),
 * for "weak" in every stats JSON (guests, one's own console, a game computer). Any time; it holds
 * for the next look.
 */
void ct_set_weak_warning(int percent);

/* Says goodbye to the host (when connected), stops, and frees everything. */
void ct_session_free(ct_session *session);

/*
 * Room codes (twelve digits): the public rooms list keeps the invite sealed under an alias.
 * ct_room_code_alias() works out the alias's id (64 hex digits) for the list's request, and keeps
 * the key in `alias` (64 bytes); 1 on success. ct_room_code_open() opens what the list answered
 * (base64url) and writes the app's invite into `invite`: 1 on success, 0 if it does not open,
 * CT_ROOM_CODE_OTHER if what it holds has another code than `digits` (the code comes from the
 * invite's secret and is worked out again from it): nobody joins with that.
 */
#define CT_ROOM_CODE_OTHER (-1)
int ct_room_code_alias(const char *digits, char *id_hex, size_t id_size, uint8_t alias[64]);
int ct_room_code_open(const char *digits, const uint8_t alias[64], const char *sealed_base64url, char *invite, size_t invite_size);

/* ------------------------------------------------------------------ one's own PS5 or PS4 */

/*
 * Looking for PS5s and PS4s on the local network, and at `address` too where it is not empty,
 * until ct_finder_free(): `found` gets each one as JSON whenever what is known of it changes:
 * {"host","name","ps5","target","state":"ready"|"standby"|"unknown","id","firmware","running"}.
 * Null when it cannot look (no network).
 */
typedef struct ct_finder ct_finder;
ct_finder *ct_finder_new(const char *address, void (*found)(void *user, const char *json), void *user);
/*
 * The same without asking the whole network at once, which iOS lets no app do without an entitlement of
 * Apple's: `known` (addresses or names, comma-separated, may be empty) and whoever answered every second, the
 * other addresses of the own network one after the other, every 20 seconds.
 */
ct_finder *ct_finder_new_each(const char *known, void (*found)(void *user, const char *json), void *user);
/* 1 while the system lets nothing out to the local network (iOS: Local Network is off for the app). */
int ct_finder_blocked(ct_finder *finder);
void ct_finder_free(ct_finder *finder);

/*
 * This app made known to a console, once, with the PIN the console shows (Settings › System ›
 * Remote Play › Pair device) and the PSN account id (base64 of 8 bytes) of the account that plays.
 * Blocking, up to about half a minute. `target` from the finder (0: as for a current PS5 or PS4).
 * 1 and into `out` {"key","morning","nickname","mac","target"} (keep it); 0 and why.
 */
int ct_console_register(const char *host, int ps5, int target, const char *account_id, const char *pin,
	char *out, size_t out_size, char *error, size_t error_size);

/* Wakes a resting console with what ct_console_register() gave (its "key"). */
int ct_console_wake(const char *host, int ps5, const char *key);

/*
 * Playing on one's own console: `registration` is what ct_console_register() gave; `height`
 * 360, 540, 720 or 1080, `fps` 30 or 60, `codec` a CT_CODEC_* (H.265 only on a PS5). The
 * callbacks used: video_config, video_frame, audio (CT_STREAM_GAME), rumble, console, ended.
 * Null and why when the registration is not one.
 */
typedef struct ct_console ct_console;
ct_console *ct_console_new(const char *host, int ps5, const char *registration, int height, int fps, int codec,
	const ct_callbacks *callbacks, char *error, size_t error_size);
int ct_console_start(ct_console *console);
void ct_console_set_pad(ct_console *console, const ct_pad *pad);
void ct_console_login_pin(ct_console *console, const char *pin);
void ct_console_request_keyframe(ct_console *console);
/* Puts the console to rest and ends the session. */
void ct_console_sleep(ct_console *console);
/* {"rtt","fps","kbps","lost","recovered","loss","weak"} as ct_session_stats_json's; about once a second */
void ct_console_stats_json(ct_console *console, char *out, size_t out_size);
/* Ends the session (if it still runs) and frees it. */
void ct_console_free(ct_console *console);

/*
 * Away from home, through PSN (as the desktop app's "Play via PSN"): the app signs in on Sony's own
 * page with "duid=" from ct_psn_client_duid() in its address, keeps the tokens and gives these
 * calls a fresh access token (it lasts about an hour; the refresh token makes a new one).
 *
 * ct_psn_ca_file(): the certificates (one PEM file) that PSN's servers are checked against: the
 * system's on Android, the app's own copy on iOS. Once, early, before the other calls here.
 */
void ct_psn_ca_file(const char *path);
/* A new id of this device for signing in (Sony's "duid"), 48 hex digits. */
void ct_psn_client_duid(char *out, size_t out_size);
/*
 * The account's PS5s that allow Remote Play, from PSN: 1 and into `out`
 * [{"duid" (64 hex digits),"name","ps5":true}], or 0 and why. Blocking, a few seconds. PSN lists
 * PS5s only; a PS4 is reached as the account's main PS4 (`duid` "" below).
 */
int ct_psn_consoles(const char *access_token, char *out, size_t out_size, char *error, size_t error_size);
/*
 * Playing on one's own console through PSN: `duid` from ct_psn_consoles() ("" for the account's
 * main PS4), `account_id` the account's id (base64 of 8 bytes), the rest as ct_console_new(); no
 * registration needed (the console takes the account through PSN). Making it touches no network.
 * The way to the console is opened in ct_console_start()/ct_console_connect(), once, which block
 * meanwhile (some seconds, up to about a minute): the console callback hears
 * {"event":"psn","step":"psn"|"console"|"connecting"} as the desktop app tells it (reaching PSN,
 * linking the console, connecting to it), then "connected" or "quit" as at home.
 */
ct_console *ct_console_new_psn(const char *access_token, const char *account_id, const char *duid, int ps5, int height,
	int fps, int codec, const ct_callbacks *callbacks, char *error, size_t error_size);
/* ct_console_start() with why it did not into `error` ("" when it did): through PSN, what blocked the way. */
int ct_console_connect(ct_console *console, char *error, size_t error_size);
/*
 * From another thread: a ct_console_start()/ct_console_connect() still opening the way through PSN
 * gives up soon (one not begun yet does not begin). Free the console once that call returned.
 */
void ct_console_cancel(ct_console *console);

/* ------------------------------------------------------------------ keyboard and mouse */

/*
 * The keyboard and the mouse as a controller, as the desktop app's (its "shooter" layout: WASD,
 * the mouse aims the right stick, its buttons R2 and L2, Space Cross, Escape Options, F8 lets
 * the mouse go). Keys by USB HID usage; mouse buttons CT_KEYPAD_MOUSE + 1 (left) to + 5. Times
 * in milliseconds of any steady clock.
 */
enum
{
	CT_KEYPAD_MOUSE = 0x40000000u,
	CT_KEYPAD_WHEEL_UP = 0x40001001u,
	CT_KEYPAD_WHEEL_DOWN = 0x40001002u
};
enum
{
	CT_KEYPAD_NOTHING = 0, /* not bound: the key is someone else's */
	CT_KEYPAD_BOUND = 1,
	CT_KEYPAD_CATCH = 2 /* the key that catches the mouse for aiming and lets it go */
};
typedef struct ct_keypad ct_keypad;
ct_keypad *ct_keypad_new(void);
void ct_keypad_free(ct_keypad *keypad);
int ct_keypad_press(ct_keypad *keypad, uint32_t input, int down);
void ct_keypad_wheel(ct_keypad *keypad, int notches, uint64_t now_ms);
void ct_keypad_move(ct_keypad *keypad, double dx, double dy, uint64_t now_ms);
/* Whether the mouse aims (moves the stick; its buttons count): on at first. */
void ct_keypad_aim(ct_keypad *keypad, int on);
void ct_keypad_release_all(ct_keypad *keypad);
/* The controller now, into `pad`; 1 when it still changes by itself (ask again soon). */
int ct_keypad_state(ct_keypad *keypad, uint64_t now_ms, ct_pad *pad);

/* ------------------------------------------------------------------ a game computer of one's own */

/*
 * Game computers (a computer that runs controltogether-host, docs/game-computer.md) on the network
 * and at `addresses` (comma-separated "host" or "host:port", may be empty), asked for `timeout_ms`:
 * into `out` a JSON array [{"id","name","kind","system","address","port","game","busy","busyWith",
 * "version","openApp"}]; how many. Blocking.
 */
int ct_gc_find(const char *addresses, uint32_t timeout_ms, char *out, size_t out_size);
/*
 * The same without asking the whole network at once (ct_finder_new_each): only `addresses`, and with `around`
 * the other addresses of the own network too, one after the other (about two seconds more).
 */
int ct_gc_find_each(const char *addresses, int around, uint32_t timeout_ms, char *out, size_t out_size);
/* A new id for this app with game computers (32 hex digits): made once and kept. */
void ct_gc_new_app_id(char *out, size_t out_size);
/* Asks a game computer to show a PIN for pairing: 1 when it shows one; 0 and why. Blocking. */
int ct_gc_ask_pin(const char *address, const char *app_id, const char *app_name, char *error, size_t error_size);
/* Pairs with the PIN it shows: 1 and {"key","hostId","name","kind"} (keep it); 0 and why. Blocking. */
int ct_gc_pair(const char *address, const char *app_id, const char *app_name, const char *host_id, const char *pin,
	char *out, size_t out_size, char *error, size_t error_size);

/*
 * Playing on a paired game computer: `pairing` what ct_gc_pair() gave. ct_gc_connect() blocks
 * until its picture starts (the console callback hears {"event":"waiting"} meanwhile). The
 * callbacks used: video_config, video_frame, audio, rumble, console ("connected", "status"
 * {"width","height","fps","title","game","mode"}, "led", "triggers", "power", "reconnecting",
 * "quit"), ended.
 */
typedef struct ct_gc ct_gc;
ct_gc *ct_gc_new(const char *address, const char *app_id, const char *app_name, const char *pairing, int height, int fps,
	const ct_callbacks *callbacks, char *error, size_t error_size);
int ct_gc_connect(ct_gc *gc, char *error, size_t error_size);
void ct_gc_cancel(ct_gc *gc);
/* The controller in hand, and its kind (a CT_CONTROLLER_*): a game computer plugs in the same where it can. */
void ct_gc_set_pad(ct_gc *gc, const ct_pad *pad, int kind);
void ct_gc_request_keyframe(ct_gc *gc);
/* 1 sleep, 2 restart, 3 shut down: the console callback hears "power". */
int ct_gc_power(ct_gc *gc, int action);
/* 1 Game Mode, 2 Desktop Mode (SteamOS). */
void ct_gc_switch_mode(ct_gc *gc, int mode);
/*
 * Its desktop from here: the pointer at x, y (0..65535 over the picture), buttons (1 left, 2 right,
 * 4 middle), the wheel moved by wheel_y/wheel_x (1/120 notches) since the last, the keys held as
 * USB HID usages; `gone` lets go of everything.
 */
void ct_gc_desktop(ct_gc *gc, int buttons, int x, int y, int wheel_y, int wheel_x, const uint8_t *keys, size_t key_count, int gone);
/* {"rtt","fps","kbps","lost","recovered","loss","weak"} as ct_session_stats_json's; about once a second */
void ct_gc_stats_json(ct_gc *gc, char *out, size_t out_size);
void ct_gc_free(ct_gc *gc);

/* ------------------------------------------------------------------ hosting from this device */

/*
 * Sharing one's own console or game computer, or this device's own screen, with friends, as the
 * desktop app's Host page: a co-play host on this device, with up to `max_guests` friends (7, or 15
 * with a relay), who get in as `policy` says: 0 Join and play, 1 Join as viewers (they watch until
 * let play), 2 Ask to join (each let in by hand). Callbacks used:
 *  - http_post: the meeting point (friends elsewhere get in without a forwarded port), the list of
 *    public rooms and the room code;
 *  - state: {"you":0,"mode","locked","players":[{"slot","name","host","canControl","inControl",
 *    "controller","battery","media","rtt","web","avatar"}],"removed":["name"] (those removed or blocked,
 *    for the stream's last scene),"pending":[{"id","name","web"}],"meet",
 *    "meetTaken" (another host holds this invite's room at the meeting point: a new invite helps),
 *    "publicAddress","invite","web" (the link for web browsers, "" without),"code" ("1234 5678 9012"
 *    while the list keeps it, else ""),"codeProblem","listed","listProblem","relay" (0 off,
 *    1 connecting, 2 connected, 3 failed),"relayError","relayFallback" (friends join this device directly),
 *    "madePrivate" (the relay went while the room was public: it stays off the list),"source" ("console", "gc",
 *    "device" or ""),"previewMs" (how often the list of public rooms takes a picture, 0 never)};
 *    Each guest also has "look" as a guest's state has it ({"kind","colour","colourDs4","colourXb","skin"}).
 *  - chat ({"seq","slot","name","text","own"}), blob (players' pictures by their "avatar" hash, and
 *    guests' skin files by their look's "skin" hash: ct_skin_check tells them apart),
 *    audio (CT_STREAM_VOICE + slot: friends' voices), cam (friends' webcams), keyframe (ct_host_share_device).
 */
typedef struct ct_host ct_host;
ct_host *ct_host_new(const char *name, const uint8_t *avatar, size_t avatar_size, int max_guests, int policy,
	const ct_callbacks *callbacks, char *error, size_t error_size);
/*
 * Before ct_host_start. The meeting point and the STUN server as ct_session_set_network() takes
 * them (meet 0: friends need the address in the invite, and there are no public rooms, room codes
 * or web browsers). 0 for a STUN server that is none.
 */
int ct_host_set_network(ct_host *host, int meet, const char *stun);
/*
 * Before ct_host_start: friends without the app join from a web browser too (the project's page,
 * through the meeting point). 0 when this build cannot.
 */
int ct_host_set_web(ct_host *host, int on);
/*
 * Before ct_host_start: every friend joins through a relay, which sends what they all get, so
 * that this device sends it only once (and the room holds 15 friends). mode 1: the project's relay
 * for supporters, `key` the supporter key or an access key for it (when the relay turns it away,
 * the session goes on without it); 2: one's own relay, `key` its link
 * ("controltogether-relay://…"); 0: none. 0 with `error` for what is not a key or a link.
 */
int ct_host_set_relay(ct_host *host, int mode, const char *key, char *error, size_t error_size);
/* Whether this build knows the project's relay (ct_host_set_relay mode 1). */
int ct_relay_offered(void);
/*
 * What friends see of the room, any time: invites and the list of public rooms. JSON:
 * {"public":bool (on the list, which needs the meeting point),"title","game","lang" (a language
 * code, "" for none),"console" ("ps5", "ps4", "pc" or ""),"titleId" ("PPSA01234" or ""),"gc":bool,
 * "cover" (the game's picture on Sony's image server, https://image.api.playstation.com/…, or "")}.
 */
void ct_host_set_room(ct_host *host, const char *json);
/*
 * A public room's pictures for the list, which shows them with the room: while the state's
 * "previewMs" is not 0 (the list takes pictures that often), a small JPEG of the game now and then
 * (at most 640x360, 48 KB), sent when the list wants one; and the players' pictures, each a 64x64
 * JPEG (at most 8 KB, size 0 for a player without one) in the order of the state's players (the
 * host first), sent when they change.
 */
void ct_host_room_picture(ct_host *host, const uint8_t *jpeg, size_t size);
void ct_host_room_faces(ct_host *host, const uint8_t *const *jpegs, const size_t *sizes, size_t count);
/* The host's supporter key: the heart for everybody, and in the list of public rooms. "" for none. */
void ct_host_set_supporter(ct_host *host, const char *key);
/* The host's own nameplate (ct_nameplate_ids(), "" for none), which the app checked it owns: everybody sees it. */
void ct_host_set_plate(ct_host *host, const char *id);
/* The host's own entrance ("" for Pop in), which the app checked it owns: everybody sees it in the state. */
void ct_host_set_entrance(ct_host *host, const char *id);
/*
 * The host's controller in its look, shown in front of the game's cover in the list of public rooms
 * (docs/public-rooms.md "The host's controller"): kind 0 none, 1 a free colour (`what` its name, `own`
 * the PS4's or the Xbox controller's own for that shape, "" for the nearest), 2 a skin (`what` its id);
 * `shape` "ds", "ds4" or "xb". A bought skin goes with its ownership proof (`proof`, ct_proof_pick) and
 * this installation's signature over the room and the skin (`seed`, 32 bytes); a supporter's room needs
 * neither (ct_host_set_supporter), and without them the list leaves a skin out.
 */
void ct_host_set_pad(ct_host *host, int kind, const char *what, const char *own, const char *shape, const char *proof, const uint8_t *seed);
/* Starts sharing: into `invite` the link for friends (with `address`, this device's own, where one is
 * given; else the meeting point alone finds it; with a relay, the relay's). */
int ct_host_start(ct_host *host, const char *address, char *invite, size_t invite_size, char *error, size_t error_size);
/* What is shared: one's own console's or game computer's picture and sound go to the guests too,
 * and everybody's controllers, mixed (ct_host_set_mode), go to it. ct_console_set_pad() and
 * ct_gc_set_pad() are then the host player's own controller. Any ct_host_share_* may come again
 * while the room runs: another source, the room and its guests stay (the one before stops feeding
 * it; from This device back to a console or game computer, who controlled before comes back). */
void ct_host_share_console(ct_host *host, ct_console *console);
void ct_host_share_gc(ct_host *host, ct_gc *gc);
/*
 * This device's own screen and sound as what is shared ("This device"): friends watch and talk
 * (nobody can press in another app on a phone, so only the host plays). The app pushes its
 * encoder's H.264 as it comes (Annex B: the parameter sets on their own, then each frame) and the
 * sound as 16-bit samples at any rate, mono or stereo (to 48 kHz stereo Opus here). ct_callbacks
 * keyframe asks the encoder for a key frame.
 */
void ct_host_share_device(ct_host *host, int width, int height, int fps);
void ct_host_device_video(ct_host *host, const uint8_t *data, size_t size);
void ct_host_device_audio(ct_host *host, const int16_t *pcm, size_t frames, int channels, int rate);
/*
 * No game at all, as the desktop's Host page has it ("Just talk": voice, webcams and chat, to meet
 * before playing): nothing is shared, the players only talk, see each other and write. Said as the
 * desktop says it, without a new kind of source (coplay StreamInfo::TalkOnly(): a computer as the
 * source with no picture size), which apps before it read as a computer that sends no picture yet;
 * guests get "talkOnly" in their state. "source" is "talk" in the host's state. After ct_host_start.
 */
void ct_host_share_talk(ct_host *host);
/*
 * The host's voice chat, as ct_session_set_mic() and ct_session_mic(): its microphone open (and
 * maybe muted); while open and not muted, what it hears goes to everybody.
 */
void ct_host_set_mic(ct_host *host, int open, int muted);
/* Lets a friend touch this device's screen (their pointer through ct_callbacks pointer), or not; "desktop" in the state's players. */
void ct_host_set_desktop(ct_host *host, int slot, int allowed);
/*
 * The host's webcam, as ct_session_set_camera() and ct_session_cam(): on or off as everybody sees it
 * (the host's "media" in the state), and while on, its pictures (JPEG) to everybody. Friends' webcams
 * come through ct_callbacks cam, by their slot.
 */
void ct_host_set_camera(ct_host *host, int on);
void ct_host_cam(ct_host *host, const uint8_t *jpeg, size_t size);
void ct_host_mic(ct_host *host, const int16_t *pcm, size_t frames, int rate);
/* 0 Together, 1 One at a time, 2 Only me, 3 Each their own controller. */
void ct_host_set_mode(ct_host *host, int mode);
void ct_host_admit(ct_host *host, const char *pending_id, int allow);
void ct_host_kick(ct_host *host, int slot);
/* Closed: nobody new gets in. */
void ct_host_lock(ct_host *host, int locked);
int ct_host_chat(ct_host *host, const char *text);
/* Stops sharing (the source goes on by itself) and frees it. */
void ct_host_free(ct_host *host);

/*
 * ---- room controls: what the desktop's player menu and room panel do, while sharing runs (most
 * may also be set before ct_host_start, and hold from then on). The state says how they stand:
 * each player's "silenced" and "keyMouse"; the room's "maxGuests", "maxGuestsLimit" (7, or 15 with a
 * relay), "systemButtons", "guestsMayWake", "guestsMaySleep", "asleep", "keyMouseNewcomers",
 * "preview", "port", "webPort", "invites" {"lan","internet","ipv6","web"} (each "" when there is
 * none; with a relay "lan" and "internet" are the same), and "upnp" {"state" (0 off, 1 asking the
 * router, 2 answered),"problem" (0 none, 1 no router answered, 2 the router has no address of the
 * internet),"external","ports":[{"port","outcome" (0 waiting, 1 opened, 2 forwarded by hand,
 * 3 taken by another device, 4 refused)}]}.
 */
/* Let them play (1) or Only let them watch (0); the choice holds when they come back. */
void ct_host_set_can_control(ct_host *host, int slot, int allowed);
/* Mute for everybody: a friend's microphone is no longer passed on to the others (1), or again (0). */
void ct_host_set_silenced(ct_host *host, int slot, int silenced);
/* Remove and block: out, and turned away for the rest of the session. */
void ct_host_block(ct_host *host, int slot);
/* Who gets in from now on, as ct_host_new's policy (0 Join and play, 1 Join as viewers, 2 Ask to join); "policy" in the state. */
void ct_host_set_join_policy(ct_host *host, int policy);
/* Room size: friends besides the host, 1 to 7 (15 with a relay); fewer than are in removes nobody. What holds now. */
int ct_host_set_max_guests(ct_host *host, int max_guests);
/*
 * New invite: from now on only the new key gets in; the invites, the link for web browsers and the
 * room code follow (the state). Who is in stays, and is handed the new one to come back with (not a
 * guest of the viewer queue; an app from before 1.4.6 cannot take it and needs it from the host).
 */
void ct_host_new_invite(ct_host *host);
/* End for everyone, new invite: every friend leaves, the chat starts empty, the game goes on. */
void ct_host_start_over(ct_host *host);
/* PS and Share for guests: whether friends' PS and Share (Create) buttons reach the console. */
void ct_host_set_system_buttons(ct_host *host, int allowed);
/* Last one out may rest it: the last friend who leaves may put the console or game computer to rest. */
void ct_host_set_guests_may_sleep(ct_host *host, int allowed);
/* Room stays while it sleeps: friends may wake the sleeping console (host_event "wake"). */
void ct_host_set_guests_may_wake(ct_host *host, int allowed);
/*
 * The console sleeps and the room stays (1): it is shared no more (the app may free it), friends
 * see that it sleeps; 0, or ct_host_share_console() with the console awake again, ends that.
 */
void ct_host_set_console_asleep(ct_host *host, int asleep);
/*
 * Mouse and keyboard, for a shared game computer: a friend's go to it (keys together, the pointer
 * one at a time), or not. Nobody has them by coming in: ct_host_set_key_mouse_newcomers() is the
 * room's switch (off at first; "keyMouseNewcomers" in the state), and with it on the host lets friends
 * one by one, who keep it when they come back; never one who only watches. A friend let
 * control the game computer (ct_host_set_desktop) points over its picture.
 */
void ct_host_set_key_mouse(ct_host *host, int slot, int allowed);
void ct_host_set_key_mouse_newcomers(ct_host *host, int allowed);
/* Live picture in the list: a public room's pictures of the game for the list ("previewMs" is 0 while off). On at first. */
void ct_host_set_room_preview(ct_host *host, int on);
/*
 * Before ct_host_start, as the desktop's Network page: the UDP port (0 any free one) and the one for
 * friends in a web browser (0: the next one, or any where the first is any); this device's own
 * address on the internet ("" none: found by itself), a name such as myhome.dyndns.org too; whether
 * the router is asked to forward the ports while sharing (UPnP). 0 for a port that is none.
 */
int ct_host_set_ports(ct_host *host, int port, int web_port);
void ct_host_set_public_address(ct_host *host, const char *address);
void ct_host_set_upnp(ct_host *host, int on);

/* ------------------------------------------------------------------ your game night */

/*
 * Your game night (docs/supporters.md "Your game night"), as the desktop's and the page's
 * (web/js/gamenight.js): the evening's best moments by coplay's rule (coplay/highlights.h), while a
 * friend's session or sharing from here runs. One night for the evening: Join again goes on with it.
 * The app steps it every half second with the session that runs now; the step takes what that
 * session heard and saw since the last one (each voice's loudness as it plays, the own one while
 * the microphone is open, the buttons each player pressed: what ct_session_want_inputs() brings for
 * a friend's session, everybody's for sharing) and who is there. It returns the id of a moment to
 * keep a picture of the game for (0: none), from `lead_ms` before now: the app keeps a few pictures
 * of the last seconds for that, and drops those of ids no longer in ct_night_kept(). Nothing of it
 * leaves the device.
 */
typedef struct ct_night ct_night;
ct_night *ct_night_new(void);
uint32_t ct_night_step_session(ct_night *night, ct_session *session, uint32_t *lead_ms);
uint32_t ct_night_step_host(ct_night *night, ct_host *host, uint32_t *lead_ms);
/* The ids of the moments kept now, as JSON: [1,4,…]. */
size_t ct_night_kept(ct_night *night, char *out, size_t size);
/*
 * The evening is over: its last round as a moment of its own ("last": its id, for a picture of now;
 * 0 none), and every moment kept in the order to offer them, the best three first:
 * {"minutes","last","moments":[{"id","kind","minute","who","words"}],"numbers":{"lengthMs","curve":[0..100
 * a minute],"laughs","longestQuietMs","players":[{"id","name","talkMs","presses","emotes","loudest"}]}}
 * ("words": "Nova lost it", "Everybody laughed"; "who": the player id it is about, 0 for everybody;
 * "numbers": the evening in numbers, as the page's highlights.js numbers() gives them). At the end: the
 * night is over then (asked again, e.g. its size first with `out` NULL, it gives the same).
 */
size_t ct_night_end(ct_night *night, char *out, size_t size);
void ct_night_free(ct_night *night);

/* ------------------------------------------------------------------ the picture's colours */

/*
 * What the picture's parameter sets (as video_config gives them, Annex B) say about its colours,
 * from the sequence parameter set: the ITU-T H.273 codes `primaries` (1 BT.709, 9 BT.2020),
 * `transfer` (1 BT.709, 16 PQ, 18 HLG) and `matrix` (1 BT.709, 9 BT.2020 non-constant), 2 for
 * "not said"; `full_range`; the luma's bit depth. 1 when the SPS was read. `hdr` is 1 for PQ or
 * HLG: the picture is HDR and wants a screen that shows it. `interlaced` is 1 when its pictures may
 * be fields (H.264 without frame_mbs_only_flag, H.265 with field_seq_flag): the renderer's
 * deinterlacing (ctrender.h) is for those only, as on the desktop.
 */
typedef struct ct_video_color
{
	int primaries, transfer, matrix;
	int full_range;
	int bit_depth;
	int hdr;
	int interlaced;
} ct_video_color;
int ct_video_color_read(int codec, const uint8_t *data, size_t size, ct_video_color *out);

/* ------------------------------------------------------------------ the picture's own colours, a decoder on the processor */

/*
 * The desktop's Settings › Picture › Custom renderer settings › Colour (libplacebo's colour
 * adjustment), for the apps' own drawing of the picture (ctpicture.cpp). Ranges and the neutral
 * value as the desktop's: brightness -1..1 (0), contrast 0..100 (1), saturation 0..100 (1), hue
 * 0..6.28 radians (0), gamma 0..100 (1), temperature -1.143..5.286 (0 is 6500 K, 1 more is 3500 K
 * more: 1667 K to 25000 K).
 */
typedef struct ct_picture_adjust
{
	float brightness, contrast, saturation, hue, gamma, temperature;
} ct_picture_adjust;
void ct_picture_neutral(ct_picture_adjust *a);
/* 1 when it changes nothing (the picture can go to the screen as it is). */
int ct_picture_is_neutral(const ct_picture_adjust *a);
/*
 * What it does to a pixel (R'G'B' 0..1, as decoded, before the screen): rgb = M * rgb + offset,
 * then pow(max(rgb, 0), exponent). m[0..8] is M row by row, m[9..11] the offset; the exponent is
 * returned (1 / gamma; a gamma of 0 makes everything black, as on the desktop).
 */
float ct_picture_matrix(const ct_picture_adjust *a, float m[12]);

/*
 * A decoder on the processor (the desktop's Hardware decoder › Off: the processor), for where the
 * device's own fails: FFmpeg's libavcodec with only its H.264 and H.265 decoders, where the core
 * was built with it (CTMOBILE_FFMPEG; the iOS app). ct_softdec_available says whether it was.
 */
typedef struct ct_softdec ct_softdec;
int ct_softdec_available(void);
/* For CT_CODEC_*; NULL without the decoder. */
ct_softdec *ct_softdec_new(int codec);
/*
 * One access unit as video_frame gives it (Annex B; parameter sets in band before a key frame).
 * 1 when a picture is ready (its size and range in the out values), 0 when none is yet, -1 on an
 * error (the next key frame starts again).
 */
int ct_softdec_decode(ct_softdec *d, const uint8_t *data, size_t size, int *width, int *height, int *full_range);
/* The ready picture as 8-bit NV12: the luma, then Cb and Cr side by side at half the size (10-bit is shifted down). */
void ct_softdec_nv12(ct_softdec *d, uint8_t *y, size_t y_stride, uint8_t *uv, size_t uv_stride);
void ct_softdec_free(ct_softdec *d);

/* The version of the co-play protocol and of this library ("1.0.1"). */
const char *ct_version(void);

#ifdef __cplusplus
}
#endif

/* The room's extras: one's own music to the room, the chat's emoji and link previews, the statistics' line */
#include "ctroom.h"
/* The desktop's renderer for the picture (Settings › Picture › Rendering, Your screen) */
#include "ctrender.h"
/* A guest's choices and extras: picture and sound, voice, joining again, the touchpad and motion, sounds */
#include "ctguest.h"
/* One's own console and game computer: quality, microphone, waking, Steam, several controllers */
#include "ctown.h"

#endif /* CTMOBILE_H */
