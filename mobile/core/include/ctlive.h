// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Going live from the phone, tablet and TV apps, as the desktop app does it (gui/src/livestream.cpp,
// docs/live-streaming.md): what this player sees and hears goes to Twitch, YouTube, TikTok or any
// RTMP or RTMPS server, one or several at the same time, straight from this device. Nothing passes
// through a server of the project's.
//
// The core does what both apps share: the stream's sound mix (the game, the others' voices as heard
// here, one's own microphone, alerts, a scene's music, the room's music where the host lets it in)
// on a steady clock, and the sending: FLV over RTMP or RTMPS (OpenSSL). Each place the stream goes to
// has a connection of its own, with the desktop's reconnects and its way of leaving pictures out when
// the upload cannot keep up: one that is slow, lost or refused does not touch the others. The app
// draws the picture (the game, the display on it, a scene), wide and, where a place takes it, a second
// one upright, laid out for phones, and encodes each once with the system's H.264 encoder, however
// many places take it; and it encodes the core's mix as AAC-LC (48 kHz, stereo) with the system's encoder.
//
// There is one stream for the whole app, as on the desktop (live::Engine::Get()): these functions
// take no handle and may be called from any thread at any time; what comes while it does not run is
// ignored. The sessions of the core (a friend's session, one's own console or game computer, hosting)
// hand it their picture and sound by themselves while it runs; the app adds only what the core does
// not see (sounds of its own, the device's own screen when that is the game).

#ifndef CTLIVE_H
#define CTLIVE_H

#include <stddef.h>
#include <stdint.h>

#include "ctmobile.h"

#ifdef __cplusplus
extern "C" {
#endif

/* What the stream is doing (ct_live_state()). */
enum
{
	CT_LIVE_OFF = 0,
	CT_LIVE_CONNECTING = 1,
	CT_LIVE_LIVE = 2,
	/* Was live, lost the connection and is making it again. */
	CT_LIVE_RECONNECTING = 3,
	/* Gave up; ct_live_stats_json()'s "error" says why. */
	CT_LIVE_FAILED = 4
};

/*
 * The two pictures a stream can have (`shape`): the wide one as on screen, the upright one laid out for
 * phones (TikTok, YouTube Shorts). Each is drawn and encoded once, however many places it goes to.
 */
enum
{
	CT_LIVE_WIDE = 0,
	CT_LIVE_UPRIGHT = 1,
	CT_LIVE_SHAPES = 2
};

/* A picture the app sends (for the servers' metadata and for knowing when an upload falls behind). */
typedef struct ct_live_picture
{
	int width;
	int height;
	int fps;
	int video_kbps;
} ct_live_picture;

/* One place the stream goes to: Twitch, TikTok, ... */
typedef struct ct_live_place
{
	/* The settings' name for it: ct_live_set_place() and ct_live_remove_place() find it by this. */
	const char *id;
	/* The server with the stream key at its end (rtmp://host[:port]/app/key or rtmps://...): never logged or shown. */
	const char *url;
	/* CT_LIVE_WIDE or CT_LIVE_UPRIGHT. */
	int shape;
} ct_live_place;

/* Parts of the stream's sound (ct_live_pcm()). */
enum
{
	/* The game, whatever the volume here. */
	CT_LIVE_GAME = 0,
	/* A player's voice as heard here (`slot`), 48 kHz mono. Left out while ct_live_set_left_out() names the slot. */
	CT_LIVE_VOICE = 1,
	/* One's own microphone while it sends (not muted), 48 kHz mono. */
	CT_LIVE_MIC = 2,
	/*
	 * A sound of one's own, played out whole after anything still playing (an alert). `slot`: the pictures whose
	 * places hear it, 1 the wide one's, 2 the upright one's, 3 (or 0) both.
	 */
	CT_LIVE_EFFECT = 3,
	/* Background music (a scene's loop), already at its level and faded; see ct_live_music_queued(). 48 kHz stereo. */
	CT_LIVE_MUSIC = 4,
	/* The room's music as it comes; only while ct_live_set_room_music(1). 48 kHz stereo. */
	CT_LIVE_ROOM_MUSIC = 5,
	/*
	 * The others' controller presses as heard here (web/js/presssounds.js in the display), already at their level:
	 * pieces with sound in them, each played as it comes (silence between them is not sent). Any rate, stereo.
	 */
	CT_LIVE_PRESSES = 6
};

typedef struct ct_live_callbacks
{
	void *user;
	/*
	 * The stream's sound, 1024 frames at 48 kHz, stereo, interleaved 16-bit, every 21.3 ms while it
	 * runs, with its time on the stream's clock (ct_live_clock_ms()), for each shape that a place takes:
	 * an alert is heard where it shows, everything else in both. The app encodes each shape's as AAC-LC
	 * (48 kHz, stereo, the bit rate of ct_live_start()) and hands each AAC frame to ct_live_audio()
	 * with the same shape and time. Called on the core's own thread.
	 */
	void (*audio)(void *user, int shape, const int16_t *pcm, size_t frames, int64_t time_ms);
	/* The next picture of this shape should be a key frame (a new connection starts with one). Any thread. */
	void (*keyframe)(void *user, int shape);
	/*
	 * The game picture as this player gets it, for the app to draw into the stream: the same as the
	 * session's ct_callbacks.video_config / video_frame (Annex B), whichever session plays (a
	 * friend's, one's own console or game computer, this device's own screen while hosting it).
	 * Only while the stream runs; at its start the last parameter sets come again, and a key frame
	 * is asked for. Called on the session's threads: hand the data on, never wait.
	 */
	void (*video_config)(void *user, int codec, int width, int height, const uint8_t *data, size_t size);
	void (*video_frame)(void *user, const uint8_t *data, size_t size, int key);
} ct_live_callbacks;

/* Where the core's calls go; set once, before ct_live_start(). Null clears them. */
void ct_live_set_callbacks(const ct_live_callbacks *callbacks);

/*
 * Goes live to `count` places at once. `pictures`: CT_LIVE_SHAPES of them, by shape (one no place takes is
 * never asked for). `audio_kbps`: the AAC. `ca_file`: the certificates (PEM) to check an RTMPS server with; null
 * or empty: OpenSSL's default places. Returns 1 if it started (a place whose address cannot be used has failed
 * then and says why); 0 with a reason if it is still ending the last stream or none of the addresses is one it
 * can use.
 */
int ct_live_start(const ct_live_picture *pictures, int audio_kbps, const char *ca_file, const ct_live_place *places, size_t count,
	char *error, size_t error_size);
/*
 * While live: another place, or this one with another address, key or shape. It connects (anew), also when it
 * had given up; the others go on. 0 when nothing runs.
 */
int ct_live_set_place(const char *id, const char *url, int shape);
/* While live: this place ends (it hears a goodbye), the others go on. The last one ends the stream. */
void ct_live_remove_place(const char *id);
/*
 * Whether a place takes this picture (one that gave up does not): the app draws and encodes only those. It can
 * change at any time while live.
 */
int ct_live_uses(int shape);
/* This device cannot make this picture: the places that take it give up with `why`, the others go on. */
void ct_live_no_picture(int shape, const char *why);
/* Ends the stream everywhere; says goodbye to the servers in the background. Safe at any time. */
void ct_live_stop(void);
/* Ends the stream and waits for it (a few seconds at most), for quitting. */
void ct_live_shutdown(void);
/* A CT_LIVE_*, the best any place has: live as soon as one is, failed when every one gave up. */
int ct_live_state(void);
/* On air or on its way there (connecting, reconnecting). */
int ct_live_running(void);
/* Milliseconds on the stream's clock: since ct_live_start(). The pictures' and sounds' times are on it. */
int64_t ct_live_clock_ms(void);

/*
 * One picture of this shape, H.264 Annex B (start codes), in the order its encoder made them, without B-frames.
 * Parameter sets (SPS, PPS) may come alone (an encoder's codec config) or in front of a key frame; the core
 * keeps each shape's newest. `key`: an IDR picture. It goes to every place of this shape; for each alone, what
 * comes while it is not connected, or while its upload falls behind (until the next key frame), is left out; so
 * are pictures and sound taken before its connection was made, which an encoder far behind hands over after it.
 */
void ct_live_video(int shape, const uint8_t *annexb, size_t size, int64_t time_ms, int key);
/* One AAC-LC frame (raw, no ADTS header) of the sound the core handed out for this shape at `time_ms`. */
void ct_live_audio(int shape, const uint8_t *aac, size_t size, int64_t time_ms);
/* The encoder in use, shown with the numbers ("MediaCodec c2.qti.avc.encoder", "VideoToolbox"). */
void ct_live_set_encoder(const char *name);
/* The app's decoder of the game picture (video_frame) needs a key frame: asks the session that plays for one. */
void ct_live_want_game_keyframe(void);

/*
 * Where the game goes in a picture, as an upright stage page says it ({type:'upright-game'},
 * web/js/live/bridge.js): its place in parts of the picture, from the top left. `whole`: all of it, as large as
 * fits there; else it fills the place and is cut: `fx`, `fy` (parts of the game) the middle of what shows, held
 * inside the game, `zoom` (1..2) how much closer. `blurred`: the same picture under everything, cut to fill the
 * picture around its middle, blurred and darker; else black. ct_live_game_wide() is the wide picture's: whole,
 * black where the shapes differ; ct_live_game_behind() is that copy's cut.
 */
typedef struct ct_live_game
{
	float x, y, w, h;
	int whole;
	int blurred;
	float zoom, fx, fy;
} ct_live_game;
void ct_live_game_wide(ct_live_game *out);
void ct_live_game_behind(ct_live_game *out);
/* What that comes to: the part of the game that shows and where, each in parts of the game and of the picture, from the top left. */
typedef struct ct_live_cut
{
	float sx, sy, sw, sh;
	float x, y, w, h;
} ct_live_cut;
void ct_live_game_cut(const ct_live_game *game, int picture_width, int picture_height, int game_width, int game_height, ct_live_cut *out);

/*
 * The game drawn with OpenGL ES 2, for an app whose decoder draws into an external texture (Android's
 * SurfaceTexture, with its matrix): everything on the thread of one context, `get_proc` that context's functions.
 * ct_live_gl_draw() fills the framebuffer bound now (`width` x `height`); `transfer` is ct_video_color's (16 PQ,
 * 18 HLG: the game is mapped to the stream's ordinary colours). ct_live_gl_still(): all of the game as RGBA, the
 * top row first. ct_live_gl_new() returns null, the others 0, where this OpenGL ES cannot.
 */
typedef struct ct_live_gl ct_live_gl;
ct_live_gl *ct_live_gl_new(void *(*get_proc)(const char *name));
void ct_live_gl_free(ct_live_gl *gl);
int ct_live_gl_draw(ct_live_gl *gl, unsigned texture, const float matrix[16], int game_width, int game_height, int transfer,
	const ct_live_game *game, int width, int height);
int ct_live_gl_still(ct_live_gl *gl, unsigned texture, const float matrix[16], int game_width, int game_height, int transfer,
	uint8_t *rgba, int width, int height);

/* Sound for the mix: interleaved 16-bit, any rate from 8 kHz (resampled to 48 kHz). `slot` only for CT_LIVE_VOICE and CT_LIVE_EFFECT. */
void ct_live_pcm(int part, int slot, const int16_t *pcm, size_t frames, int channels, int rate);
/* Frames of CT_LIVE_MUSIC waiting to be mixed; a player keeps about a quarter of a second ahead. */
size_t ct_live_music_queued(void);
/* Loudness of the game, the voices and one's own microphone in the stream, percent (0..200). */
void ct_live_set_levels(int game_percent, int voices_percent, int mic_percent);
/* Whether the others' voices and one's own microphone go into the stream (the Live streaming page's switches). */
void ct_live_set_parts(int voices, int mic);
/* Players (bit `slot`) whose voice stays out: they asked to be left out of streams, or are muted here. */
void ct_live_set_left_out(uint64_t slots);
/* The host lets its music into the players' streams (kMediaMusicInStreams). Off at start. */
void ct_live_set_room_music(int allowed);

/*
 * Browser sources: web pages in the stream (docs/live-streaming.md; web/js/live/sources.js has their rules). What such
 * a page says of its sound, one message of web/js/live/pagesound.js as the app's web view hands it over ("ctpage1|s|..."
 * with a piece of it, "ctpage1|d|..." for some that cannot be had): `source` is the source's id, `gain` its level (1: as
 * it is), `shapes` the pictures whose places hear it (1 the wide one's, 2 the upright one's, 3 both, 0 none), `here`
 * whether this device plays it too (ct_live_pages_here()). Every sound of a page is a part of its own, at its own rate.
 * It comes from a page of the internet: whatever is wrong in it is left out. Returns a CT_LIVE_PAGE_*.
 */
enum
{
	/* Not one of its messages, or a broken one. */
	CT_LIVE_PAGE_NONE = 0,
	CT_LIVE_PAGE_SOUND = 1,
	/* Some of the page's sound cannot be taken into the stream: the site it comes from does not allow that. */
	CT_LIVE_PAGE_DEAF = 2
};
int ct_live_page(const char *source, const char *message, size_t size, float gain, unsigned shapes, int here);
/*
 * The voice that reads the viewers' chat out loud (web/js/live/chat.js, ReadAloud), in pieces of about 40 ms at the pace
 * it is heard: interleaved 16-bit sound with one or two channels at `rate`. `gain`, `shapes` and `here` as for
 * ct_live_page(); on this device it comes out of ct_live_pages_here() with the pages.
 */
void ct_live_voice(const int16_t *pcm, size_t frames, int channels, int rate, float gain, unsigned shapes, int here);
/*
 * What the pages play on this device now, mixed: always `frames` at 48 kHz, interleaved 16-bit stereo, silence where
 * there is none. Also while no stream runs. Returns 0 once none has played for a few seconds: the app closes its output
 * until ct_live_page() gives it the next. For one output, pulled at its own pace; any thread.
 */
int ct_live_pages_here(int16_t *pcm, size_t frames);

/*
 * The numbers, as JSON, for all places together: {"state":"off|connecting|live|reconnecting|failed","kbps",
 * "frames" (pictures of both shapes, each once), "dropped", "seconds" (since the first place was live),
 * "reconnects","encoder","error" (the last problem of a place that is not live),"server","places"}; "server" is
 * the first place's scheme://host[:port], never the key. "places" is each one by its id: {"shape":"wide|upright",
 * "state","error","kbps","seconds" (of its current connection),"dropped","reconnects"}. After every place gave up
 * they stay as they were until the next start. Returns the length written (without the terminating zero), or, with
 * `out` null, the length it needs now.
 */
size_t ct_live_stats_json(char *out, size_t size);

/*
 * A QR code of `text` as SVG, as the desktop's stream scenes draw it (light ground, two modules of
 * border). Returns the length written, 0 if it does not fit.
 */
size_t ct_qr_svg(const char *text, char *out, size_t size);

/*
 * What the others in the session see of it (MediaFlags in coplay/include/coplay/protocol.h): this
 * player is live now (kMediaLive: the red LIVE next to the name; set once on air, as the desktop
 * does), and asks to be left out of everybody else's streams (kMediaNoStreams, Settings › Voice ›
 * When others go live). For a guest's session and for hosting from this device.
 */
void ct_session_set_live(ct_session *session, int live, int leave_me_out);
void ct_host_set_live(ct_host *host, int live, int leave_me_out);
/*
 * Live on Twitch and wanting it shown in the public room list ("Show my stream in the room list"):
 * the channel's login (a-z0-9_, 3 to 25), or "" . A guest's goes to the host with its Ping; a host
 * puts its own first and its guests' after it into the room's announcement.
 */
void ct_session_set_twitch(ct_session *session, const char *login);
void ct_host_set_twitch(ct_host *host, const char *login);

#ifdef __cplusplus
}
#endif

#endif
