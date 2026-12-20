// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Clips in the phone, tablet and TV apps (docs/clips.md), as the desktop app has them (gui/src/clips.cpp):
// the last seconds of a session kept in memory as the pieces they came in (coplay/clip.h), and one of
// them a file once the player asks for it. The sessions of the core (a friend's session, one's own console or
// game computer, sharing from here) hand over their picture, sounds, webcams and who is there by themselves.
//
// The app shows a kept clip with the page's own trim page (web/clip.html, js/clip/), which draws the video and
// encodes its picture; its sound and the MP4 are made here (ct_clip_video_*), with the system's AAC encoder.
//
// There is one store for the whole app: no handle, any thread, any time.

#ifndef CTCLIP_H
#define CTCLIP_H

#include <stddef.h>
#include <stdint.h>

#include "ctmobile.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Keeps the last seconds from now on: while something plays and Settings › General › Clips is on. Off, it
 * keeps nothing and forgets what it had; a new session starts with off and on.
 */
void ct_clip_set_on(int on);
int ct_clip_on(void);
/* How many: 15, 30 (the usual) or 60, another number is the usual one; also while one plays, from then on. */
void ct_clip_set_seconds(int seconds);
/* Playing alone (one's own console without a room): whose name and picture are in a clip. Null: nobody's. */
void ct_clip_alone(const char *name, const uint8_t *picture, size_t size);
/*
 * Before it: how the one who plays alone looks. `controller`: a controller kind (CT_CONTROLLER_*, 0: none), the free
 * colours as in ct_session_set_look(), the nameplate's id ("" for none), a controller skin's file or null.
 */
void ct_clip_alone_look(int controller, const char *colour, const char *colour_ds4, const char *colour_xb, const char *plate, const uint8_t *skin, size_t skin_size);

/*
 * The last seconds as a file (".ctclip", written whole or not at all). `game`: what was played, or "";
 * `made_ms`: now, Unix time in milliseconds. How many seconds it has; 0 when there is nothing to keep yet,
 * -1 when the file could not be written.
 */
int ct_clip_save(const char *path, const char *game, int64_t made_ms);
/* Everybody in the session reads "… saved a clip of the last 30 seconds"; nothing of the clip is sent. */
void ct_session_tell_clip(ct_session *session, int seconds);
void ct_host_tell_clip(ct_host *host, int seconds);

/*
 * The video of a part of a kept clip: `from_ms` and `to_ms` on the clip's own clock, its picture's size.
 * Null when the file is no clip. One thread at a time.
 */
typedef struct ct_clip_video ct_clip_video;
ct_clip_video *ct_clip_video_new(const char *clip, uint32_t from_ms, uint32_t to_ms, int width, int height);
/* Before its sound is asked for: the volumes in percent, and who is not heard (one bit a slot). */
void ct_clip_video_levels(ct_clip_video *video, int game, int voice, uint32_t silent_slots);
/* And a sound of its own in it, as an emote's: 48 kHz, stereo, interleaved, at a moment of the clip's clock, `gain` in percent. */
void ct_clip_video_extra(ct_clip_video *video, uint32_t at_ms, int gain, const int16_t *samples, size_t frames);
/* One encoded picture, H.264 Annex B, in order, without B-frames, `time_us` from the video's beginning. 0 if it is none. */
int ct_clip_video_picture(ct_clip_video *video, const uint8_t *annexb, size_t size, int64_t time_us, int key);
/*
 * The sound to encode: 48 kHz, stereo, interleaved, from frame `at` on. Returns how many frames were
 * written, 0 at the end. With both `out` null and `frames` 0: how many there are in all.
 */
size_t ct_clip_video_sound(ct_clip_video *video, size_t at, int16_t *out, size_t frames);
/* The AAC encoder's AudioSpecificConfig, and how many samples its run-up has (before the first AAC frame). */
void ct_clip_video_aac_config(ct_clip_video *video, const uint8_t *config, size_t size, int priming);
/* One AAC-LC frame (1024 samples, no ADTS header). */
void ct_clip_video_aac(ct_clip_video *video, const uint8_t *data, size_t size);
/* Writes the MP4, whole or not at all; `end_us`: when the last picture ends. 0 if it could not. */
int ct_clip_video_finish(ct_clip_video *video, const char *path, int64_t end_us);
void ct_clip_video_free(ct_clip_video *video);

#ifdef __cplusplus
}
#endif

#endif
