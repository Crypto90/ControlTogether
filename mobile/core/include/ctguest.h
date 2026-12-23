/* SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL */

/*
 * A guest's choices and extras, as the desktop app has them for someone who joins (ctmobile.h
 * includes this): picture and sound or the controller only, the voice chat and the room's music
 * (lowered while someone talks), webcams, being left out of streams, joining again by itself after
 * a drop, leaving with the console put to rest, the picture's numbers for the host, a controller
 * switched off, the touchpad and the motion sensors of a DualSense or DualShock 4, the controller's
 * extras of the desktop's settings (the stream menu's buttons, the D-pad as the touchpad), the
 * sounds the apps play, the microphone's level, and the keyboard's and mouse's own bindings.
 */

#ifndef CTGUEST_H
#define CTGUEST_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct ct_session ct_session;
typedef struct ct_console ct_console;
typedef struct ct_gc ct_gc;
typedef struct ct_pad ct_pad;
typedef struct ct_keypad ct_keypad;

/* ------------------------------------------------------------------ what comes to us */

/*
 * Each of these any time, before ct_session_connect() too.
 *
 * Picture and sound (on at first): 0 is "With my controller only": no picture, no game sound and no
 * room music here (one sits in front of the same TV), while rumble, haptics and the adaptive
 * triggers still come.
 */
void ct_session_set_picture_and_sound(ct_session *session, int on);
/* Take part in the voice chat (on at first): the others' voices come; the microphone is ct_session_set_mic(). */
void ct_session_set_voice(ct_session *session, int on);
/* Voices on (1) or off (0): in the voice chat, the others' voices are handed on or not. */
void ct_session_set_voices_heard(ct_session *session, int on);
/* The room's music on (1, at first) or off for us. */
void ct_session_set_music_on(ct_session *session, int on);
/* Lower the music while someone talks (on at first): to 30 % while somebody else's voice is heard. */
void ct_session_set_music_duck(ct_session *session, int on);
/* A player muted just for us (1) or heard again: their voice is not handed on, nor lowers the music. */
void ct_session_mute_player(ct_session *session, int slot, int muted);
/* Show the other players' webcams (on at first): their pictures come through the cam callback. */
void ct_session_set_cams(ct_session *session, int on);
/* Leave me out of their streams: our voice, webcam and name stay out of what the others stream. */
void ct_session_set_no_streams(ct_session *session, int on);

/* ------------------------------------------------------------------ dropped, and leaving */

/*
 * Reconnect by itself (on at first): a lost connection, or a host getting its console back, is
 * joined again for up to 90 seconds; the session stays as it is (the same callbacks, our choices
 * kept). Meanwhile the console callback hears {"event":"rejoin","state":"lost"} (the connection) or
 * {"event":"rejoin","state":"host"} (the host's console), then {"event":"rejoin","state":"back"};
 * the ended callback only once it gives up (CT_END_LOST), or with {"event":"rejoin","state":"codec"}
 * first when the host came back with another video codec (join again for its picture).
 */
void ct_session_set_rejoin(ct_session *session, int on);
/* Whether it is joining again right now. */
int ct_session_rejoining(ct_session *session);
/*
 * The host made a new invite while we are in and handed it to us (not to a guest of its viewer queue):
 * the console callback hears {"event":"invite","invite":"controltogether://…"}. The one we joined with
 * leads in no more: joining again by itself uses the new one, and the app keeps it in its place.
 */
/*
 * ct_session_free() puts the host's console to rest as it says goodbye (1), where the host lets us:
 * "maySleep" of our player in the state, from 0.8.1 the last one out. Else it only leaves.
 */
void ct_session_set_leave_rest(ct_session *session, int on);

/* ------------------------------------------------------------------ the picture's numbers */

/*
 * What only the app knows of the picture, about once a second, for the host's statistics of its
 * guests: pictures shown here a second, a picture's time in the decoder (ms), pictures that arrived
 * but were not shown since joining; negative when not known.
 */
void ct_session_set_shown_stats(ct_session *session, double shown_fps, double decode_ms, int64_t dropped);

/* ------------------------------------------------------------------ the controller */

/*
 * Disconnect controller (1): the game gets nothing from us and nobody sees a controller of ours,
 * until 0 again; what was held is let go at once.
 */
void ct_session_set_controller_off(ct_session *session, int off);

/* The touchpad of a DualSense or DualShock 4, in the DualSense's own steps. */
enum
{
	CT_TOUCHPAD_WIDTH = 1920,
	CT_TOUCHPAD_HEIGHT = 1080
};

/* A finger on the touchpad: x 0..1919, y 0..1079 from its top left; `id` the app's own for that finger, -1: none. */
typedef struct ct_touch
{
	int id;
	int x, y;
} ct_touch;

/*
 * The motion sensors: the rotation in radians a second, the acceleration in g (gravity in it), as
 * SDL counts them for a controller held in front of one: x to the right, y up, z towards the
 * player. `time_us` when they measured, in microseconds of any steady clock.
 */
typedef struct ct_motion
{
	float gyro_x, gyro_y, gyro_z;
	float accel_x, accel_y, accel_z;
	uint64_t time_us;
} ct_motion;

/*
 * The fingers on the controller's touchpad (two places; the touchpad's button is CT_BUTTON_TOUCHPAD
 * of the pad), and its motion (null: none, it lies still): the core works out how it is held, as
 * the desktop app does, and the console gets both with the buttons and sticks.
 */
void ct_session_set_touches(ct_session *session, const ct_touch touches[2]);
void ct_session_set_motion(ct_session *session, const ct_motion *motion);
/* The same for one's own console, and for a game computer of one's own. */
void ct_console_set_touches(ct_console *console, const ct_touch touches[2]);
void ct_console_set_motion(ct_console *console, const ct_motion *motion);
void ct_gc_set_touches(ct_gc *gc, const ct_touch touches[2]);
void ct_gc_set_motion(ct_gc *gc, const ct_motion *motion);

/*
 * The controller's extras of the desktop's settings, between the controller as the app reads it
 * and what goes to the game: the stream menu's buttons (General › Stream menu on the controller)
 * and the D-pad as the touchpad (Controllers › Touchpad from the D-pad). One for the app.
 */
typedef struct ct_padfx ct_padfx;
ct_padfx *ct_padfx_new(void);
void ct_padfx_free(ct_padfx *fx);
/* The stream menu's buttons, held together: CT_BUTTON_* bits, 0 none. */
void ct_padfx_set_menu_buttons(ct_padfx *fx, uint32_t buttons);
/*
 * Swipe with the D-pad: `step` how far one press moves on the touchpad (1..1079; 0 off), and the
 * buttons held together that switch the D-pad between itself and swiping (CT_BUTTON_* bits).
 */
void ct_padfx_set_dpad_touch(ct_padfx *fx, int step, uint32_t switch_buttons);
enum
{
	/* The stream menu's buttons were just held together: open the menu. */
	CT_PADFX_MENU = 1,
	/* A swipe goes on by itself: ask again in about 10 ms. */
	CT_PADFX_AGAIN = 2
};
/*
 * The controller as read (`in`) at `now_ms` into what goes to the game (`out`), and the D-pad's
 * finger on the touchpad (`touch`, id -1 without one); CT_PADFX_* bits.
 */
int ct_padfx_apply(ct_padfx *fx, const ct_pad *in, uint64_t now_ms, ct_pad *out, ct_touch *touch);
/* A button's bit from the desktop's settings' numbering (1 Cross … 16 PS, as its lists have them); 0 for 0. */
uint32_t ct_button_from_index(int index);

/* ------------------------------------------------------------------ sounds and the microphone */

enum
{
	/* The speaker test: a chime on the left, then on the right, then on both (3.2 s), the desktop's. */
	CT_SOUND_SPEAKER_TEST = 0,
	/* One's turn comes in half a minute. */
	CT_SOUND_TURN_SOON = 1,
	/* One's turn has come: the controller is ours. */
	CT_SOUND_TURN_NOW = 2
};
/*
 * A sound the apps play, by name: the recording web/sounds/<name>.flac (48 kHz stereo; the apps carry
 * web/sounds), the same the desktop and the page play. Null for an unknown kind.
 */
const char *ct_sound_file(int kind);
/* When the speaker test's parts start, in ms: left, right, both, the end (4 numbers). */
void ct_sound_speaker_steps(int steps_ms[4]);

/*
 * How loud the microphone hears one (mono 16-bit samples), 0..100 on the desktop's scale (-60..0
 * dBFS), and the mark from which the others hear one (the voice chat sends nothing quieter).
 */
int ct_voice_level(const int16_t *pcm, size_t frames);
int ct_voice_gate(void);

/* ------------------------------------------------------------------ keyboard and mouse, one's own */

/*
 * The keys and the mouse as Settings › Keyboard & mouse sets them (web/keys.html, the page's own
 * dialog): first ct_keypad_unbind_all(), then each input of each function. Functions in the
 * desktop's order (keymouse::Function, web/js/keypad.js FUNCTIONS): 0 Cross, 1 Circle, 2 Square,
 * 3 Triangle, 4..7 the D-pad up, down, left, right, 8 L1, 9 R1, 10 L2, 11 R2, 12 L3, 13 R3,
 * 14 Options, 15 Create, 16 Touchpad, 17 PS, 18..21 the left stick up, down, left, right, 22..25
 * the right stick's, 26 Walk, 27 the key that catches the mouse for aiming. An input is a key's USB
 * HID usage, or CT_KEYPAD_MOUSE + 1..5, CT_KEYPAD_WHEEL_UP, CT_KEYPAD_WHEEL_DOWN.
 */
void ct_keypad_unbind_all(ct_keypad *keypad);
void ct_keypad_bind(ct_keypad *keypad, int function, uint32_t input);
/*
 * How the mouse aims, as the desktop's (keymouse::Options): the right stick (1) or the left,
 * sensitivity across and up and down (1 as it comes), the acceleration's four points (0..1, none
 * below the one before), the dead zone (0..0.5), smoothing (8..80 ms), what the mouse counts while
 * the aim button is held (aim_factor), that button (0 L2, 1 L1, 2 none), up and down inverted, and
 * how far the left stick goes while Walk is held (0.2..0.9).
 */
void ct_keypad_options(ct_keypad *keypad, int right_stick, double sens_x, double sens_y, const double curve[4],
	double dead_zone, int smoothing_ms, double aim_factor, int aim_button, int invert_y, double walk);

#ifdef __cplusplus
}
#endif

#endif /* CTGUEST_H */
