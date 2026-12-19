// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Going live from the phone, tablet and TV apps, as the desktop app does it (gui/src/livestream.cpp,
// docs/live-streaming.md): what this player sees and hears goes to Twitch, or any RTMP or RTMPS
// server, straight from this device. Nothing passes through a server of the project's.
//
// The core does what both apps share: the stream's sound mix (the game, the others' voices as heard
// here, one's own microphone, alerts, a scene's music, the room's music where the host lets it in)
// on a steady clock, and the sending: FLV over RTMP or RTMPS (OpenSSL), with the desktop's
// reconnects and its way of leaving pictures out when the upload cannot keep up. The app draws the
// picture (the game, the display on it, a scene) and encodes it with the system's H.264 encoder, and
// encodes the core's mix as AAC-LC (48 kHz, stereo) with the system's encoder.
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

/* Parts of the stream's sound (ct_live_pcm()). */
enum
{
	/* The game, whatever the volume here. */
	CT_LIVE_GAME = 0,
	/* A player's voice as heard here (`slot`), 48 kHz mono. Left out while ct_live_set_left_out() names the slot. */
	CT_LIVE_VOICE = 1,
	/* One's own microphone while it sends (not muted), 48 kHz mono. */
	CT_LIVE_MIC = 2,
	/* A sound of one's own, played out whole after anything still playing (an alert). */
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
	 * runs, with its time on the stream's clock (ct_live_clock_ms()). The app encodes it as AAC-LC
	 * (48 kHz, stereo, the bit rate of ct_live_start()) and hands each AAC frame to ct_live_audio()
	 * with the same time. Called on the core's own thread.
	 */
	void (*audio)(void *user, const int16_t *pcm, size_t frames, int64_t time_ms);
	/* The next picture should be a key frame (a new connection starts with one). Any thread. */
	void (*keyframe)(void *user);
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
 * Goes live: `url` is the server with the stream key at its end (rtmp://host[:port]/app/key or
 * rtmps://...), never logged or shown. `ca_file`: the certificates (PEM) to check an RTMPS server
 * with; null or empty: OpenSSL's default places. `width`, `height`, `fps`, `video_kbps` describe the
 * picture the app sends (for the server's metadata and for knowing when the upload falls behind),
 * `audio_kbps` the AAC. Returns 1 if it started; 0 with a reason if it is still ending the last
 * stream or the address is not one it can use.
 */
int ct_live_start(const char *url, const char *ca_file, int width, int height, int fps, int video_kbps, int audio_kbps,
	char *error, size_t error_size);
/* Ends the stream; says goodbye to the server in the background. Safe at any time. */
void ct_live_stop(void);
/* Ends the stream and waits for it (a few seconds at most), for quitting. */
void ct_live_shutdown(void);
/* A CT_LIVE_*. */
int ct_live_state(void);
/* On air or on its way there (connecting, reconnecting). */
int ct_live_running(void);
/* Milliseconds on the stream's clock: since ct_live_start(). The pictures' and sounds' times are on it. */
int64_t ct_live_clock_ms(void);

/*
 * One picture, H.264 Annex B (start codes), in the order the encoder made them, without B-frames.
 * Parameter sets (SPS, PPS) may come alone (an encoder's codec config) or in front of a key frame;
 * the core keeps the newest. `key`: an IDR picture. Pictures that come while not connected, or while
 * the upload falls behind (until the next key frame), are left out; so are pictures and sound taken before
 * the connection was made, which an encoder far behind hands over after it.
 */
void ct_live_video(const uint8_t *annexb, size_t size, int64_t time_ms, int key);
/* One AAC-LC frame (raw, no ADTS header) of the sound the core handed out at `time_ms`. */
void ct_live_audio(const uint8_t *aac, size_t size, int64_t time_ms);
/* The encoder in use, shown with the numbers ("MediaCodec c2.qti.avc.encoder", "VideoToolbox"). */
void ct_live_set_encoder(const char *name);
/* The app's decoder of the game picture (video_frame) needs a key frame: asks the session that plays for one. */
void ct_live_want_game_keyframe(void);

/* Sound for the mix: interleaved 16-bit, any rate from 8 kHz (resampled to 48 kHz). `slot` only for CT_LIVE_VOICE. */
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
 * The numbers, as JSON: {"state":"off|connecting|live|reconnecting|failed","kbps","frames","dropped",
 * "seconds","reconnects","encoder","error","server"}; "server" is scheme://host[:port], never the key.
 * Returns the length written (without the terminating zero).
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
