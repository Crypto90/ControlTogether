/* SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL */

/*
 * One's own PS5, PS4 and game computer, the rest of what the desktop app does with them (included
 * by ctmobile.h): the console's stream quality and microphone, registering through PSN without
 * the PIN, waking a resting console and playing once it is up; a game computer's quality, what it
 * shares, its microphone, waking it over the network, its update, Steam's Big Picture and games,
 * and several controllers in hand, each its own player.
 */

#ifndef CTOWN_H
#define CTOWN_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ------------------------------------------------------------------ one's own PS5 or PS4 */

/*
 * Stream quality (the desktop's Settings › Stream quality): the bit rate the console is asked for,
 * in kbit/s (2000 to 100000; 0: what the resolution uses by itself: 2, 6, 10 or 15 Mbit/s for 360p,
 * 540p, 720p, 1080p). Before ct_console_start()/ct_console_connect().
 */
void ct_console_set_bitrate(ct_console *console, int kbps);

/*
 * The desktop's Sound & Wi-Fi › Weak connection, before ct_console_start()/ct_console_connect(): the
 * most loss told to the console (per cent, 0 to 100; the desktop's default 5), so that it keeps the
 * quality up, and whether a picture error correction cannot repair asks it for a key frame (the
 * desktop's "Fresh picture after a failed repair", off by default). ct_console_stats_json() says
 * the loss now as "loss" (per cent), for the warning about weak Wi-Fi.
 */
void ct_console_set_link(ct_console *console, int loss_percent, int fresh_picture);

/*
 * Wake up & play: the console rests. ct_console_start()/ct_console_connect() wakes it first with
 * its registration's key, sends that again each second while it still rests, and connects once the
 * network shows it up (the console callback hears {"event":"waking"} meanwhile); after 25 seconds
 * without it, it gives up with the desktop's words. ct_console_cancel() stops the waiting. Not for a
 * console reached through PSN, which PSN wakes itself.
 */
void ct_console_wake_first(ct_console *console);

/*
 * The console's microphone (not the voice chat): the console hears what this device's microphone
 * hears, as through a DualSense's own, for its party chat and its games. Open it (the console is
 * told once that a microphone is there) and unmute or mute it as the desktop's microphone button
 * does; while open and not muted, ct_console_mic() takes mono 16-bit samples at any rate, sent as
 * the console wants them (Opus, 48 kHz, 10 ms frames of 40 bytes). Any time: before the session
 * is up it is done once it is.
 */
void ct_console_set_mic(ct_console *console, int open, int muted);
void ct_console_mic(ct_console *console, const int16_t *pcm, size_t frames, int rate);

/*
 * Registering a console through PSN, without its PIN (the desktop's "Register by itself"): the
 * account signed in (`access_token`, `account_id` as for ct_console_new_psn) registers its console
 * `duid` (from ct_psn_consoles(); "" for a PS4: the account's main PS4, whose `name` as the network
 * shows it has to be the name it registers under). Blocking, up to about a minute. 1 and into `out`
 * what ct_console_register() gives; 0 and why.
 */
int ct_console_register_psn(const char *access_token, const char *account_id, const char *duid, int ps5, const char *name,
	char *out, size_t out_size, char *error, size_t error_size);

/* ------------------------------------------------------------------ one's own game computer */

/*
 * A game computer's console callback hears, besides what ct_gc_new() says: {"event":"modes","mode","switching",
 * "features","takesMic","pads","padsProblem"} when one of them changes (its mode, a switch under way, what it can
 * do, the controllers it plugged in and why there are none or one is not what it is), {"event":"waking"} and
 * {"event":"awake"} (ct_gc_set_wake), "games" and "launch" (ct_gc_list_games, ct_gc_launch).
 */

/* What a game computer can do (ct_gc_features(); its status' GcFeature bits, docs/game-computer.md). */
enum
{
	/* It takes another bit rate while playing (ct_gc_set_bitrate), 1.0.0 and newer */
	CT_GC_FEATURE_RATE = 1u << 2,
	CT_GC_FEATURE_POWER = 1u << 7,
	CT_GC_FEATURE_LAUNCH = 1u << 8,
	CT_GC_FEATURE_HEVC = 1u << 9,
	CT_GC_FEATURE_AV1 = 1u << 10,
	CT_GC_FEATURE_HDR = 1u << 11,
	CT_GC_FEATURE_MIC = 1u << 12,
	CT_GC_FEATURE_DISPLAY_MATCH = 1u << 13
};

/*
 * Before ct_gc_connect(), as the desktop's Settings › Stream quality › Game computers: the bit rate
 * (kbit/s, 2000 to 100000; 0 Auto: adapts to the network, starting where the desktop's Auto does for
 * this picture), the codecs this device decodes and wants (CT_GC_FEATURE_HEVC, CT_GC_FEATURE_AV1;
 * 0 H.264 alone: the game computer chooses among them, HEVC first), HDR10 where both can, and its
 * screen set to the picture's height and frame rate while playing ("Match its screen to this one").
 */
void ct_gc_set_quality(ct_gc *gc, int kbps, uint32_t codecs, int hdr, int match_screen);

/*
 * While playing, as the desktop's room panel: the bit rate from now on (kbit/s, 0 Auto, as
 * ct_gc_set_quality's); a game computer of 1.0.0 or newer takes it at once, an older one keeps its own.
 * Returns whether it takes it.
 */
int ct_gc_set_bitrate(ct_gc *gc, int kbps);

/*
 * What it shares (the desktop's "What it shares…"): one of its windows or screens as
 * ct_gc_targets() listed it (one object of that array), or null/"" for its whole screen. Before
 * ct_gc_connect().
 */
void ct_gc_set_target(ct_gc *gc, const char *target_json);

/*
 * Asleep (not found on the network, and it said which adapters wake it: "wake" of ct_gc_find()):
 * ct_gc_connect() sends the magic packet for each of `macs` (comma-separated "aa:bb:cc:dd:ee:ff") to
 * every network here and to its address first, and again each second while it wakes, up to a minute
 * and a half (the console callback hears {"event":"waking"} meanwhile). Before ct_gc_connect().
 */
void ct_gc_set_wake(ct_gc *gc, const char *macs);

/*
 * Controllers it plugs in at the start, for a game computer older than 1.0.0 (a newer one plugs in
 * as many as ct_gc_set_pads() sends): 1 to 4. Before ct_gc_connect().
 */
void ct_gc_set_players(ct_gc *gc, int pads);

/*
 * Several controllers in hand, each its own player (player 1 the first, up to 4), with the kind of
 * each (a CT_CONTROLLER_*), which a game computer of 1.0.0 plugs in the same. While it is shared
 * with friends, the first is the host's own (as ct_gc_set_pad()).
 */
void ct_gc_set_pads(ct_gc *gc, const ct_pad *pads, const int *kinds, size_t count);

/* What the game computer can do now (CT_GC_FEATURE_* bits of its status), 0 before it answered. */
uint32_t ct_gc_features(ct_gc *gc);

/*
 * Its microphone ("ControlTogether microphone" there, for its games, Steam and Discord; Linux and
 * SteamOS): open and not muted, ct_gc_mic() takes mono 16-bit samples at any rate (Opus, 48 kHz,
 * 20 ms frames). Only where it takes one (CT_GC_FEATURE_MIC); asked for at the start.
 */
void ct_gc_set_mic(ct_gc *gc, int open, int muted);
void ct_gc_mic(ct_gc *gc, const int16_t *pcm, size_t frames, int rate);
/* Whether it takes this device's microphone now (both said so). */
int ct_gc_takes_mic(ct_gc *gc);

/*
 * Steam there (CT_GC_FEATURE_LAUNCH): its installed games, which the console callback hears as
 * {"event":"games","games":[{"appid","name"}],"problem"}; and starting Big Picture (`appid` 0) or a
 * game, answered by {"event":"launch","op":2|3,"ok","text"}. 0 where it cannot.
 */
int ct_gc_list_games(ct_gc *gc);
int ct_gc_launch(ct_gc *gc, uint32_t appid);

/*
 * The windows and screens a paired game computer can share, asked for `timeout_ms`: 1 and into
 * `out` a JSON array [{"kind","handle","title","app","pid","width","height","game","xbox","token"}]
 * ("handle" as text), or 0 and why. Blocking.
 */
int ct_gc_targets(const char *address, const char *app_id, const char *pairing, uint32_t timeout_ms, char *out, size_t out_size,
	char *error, size_t error_size);

/*
 * Asks a paired game computer that updates itself ("updates" of ct_gc_find()) to update once nobody
 * plays on it: 1 it will, 2 it came with the app there (updating the app there updates it), 3 it
 * cannot now (why into `text`); 0 no answer, -1 it does not know this app any more. Blocking.
 */
int ct_gc_update(const char *address, const char *app_id, const char *pairing, char *text, size_t text_size);

#ifdef __cplusplus
}
#endif

#endif /* CTOWN_H */
