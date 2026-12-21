// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// A guest's choices and extras for the Android app (net.gamernova.controltogether.GuestNative), from
// the shared core's ctguest.h: what comes to us, joining again by itself, leaving with the console
// put to rest, the picture's numbers for the host, the controller switched off, its touchpad and
// motion, the stream menu's buttons and the D-pad as the touchpad, the apps' sounds, the
// microphone's level, and the keyboard's and mouse's own bindings.

#include <jni.h>

#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

#include "ctmobile.h"

namespace ctjni {
ct_session *SessionOf(jlong h);
ct_console *ConsoleOf(jlong h);
ct_gc *GcOf(jlong h);
}

namespace {

ct_session *S(jlong h) { return ctjni::SessionOf(h); }

ct_keypad *K(jlong k) { return reinterpret_cast<ct_keypad *>(k); }

/** UTF-8 bytes as a string (null: empty). */
std::string Text(JNIEnv *env, jbyteArray a)
{
	if(!a)
		return std::string();
	const jsize n = env->GetArrayLength(a);
	std::string out(static_cast<size_t>(n), '\0');
	if(n)
		env->GetByteArrayRegion(a, 0, n, reinterpret_cast<jbyte *>(&out[0]));
	return out;
}

ct_padfx *Fx(jlong fx) { return reinterpret_cast<ct_padfx *>(fx); }

/** [id0, x0, y0, id1, x1, y1] as the core's two fingers (missing ones: none). */
void Touches(JNIEnv *env, jintArray a, ct_touch out[2])
{
	jint v[6] = { -1, 0, 0, -1, 0, 0 };
	if(a)
	{
		const jsize n = env->GetArrayLength(a);
		env->GetIntArrayRegion(a, 0, std::min<jsize>(n, 6), v);
	}
	for(int i = 0; i < 2; i++)
	{
		out[i].id = v[i * 3] < 0 ? -1 : v[i * 3];
		out[i].x = std::max(0, std::min(CT_TOUCHPAD_WIDTH - 1, static_cast<int>(v[i * 3 + 1])));
		out[i].y = std::max(0, std::min(CT_TOUCHPAD_HEIGHT - 1, static_cast<int>(v[i * 3 + 2])));
	}
}

/** [gx, gy, gz, ax, ay, az] as the core's motion; false for none. */
bool Motion(JNIEnv *env, jfloatArray a, jlong time_us, ct_motion &m)
{
	if(!a || env->GetArrayLength(a) < 6)
		return false;
	jfloat v[6];
	env->GetFloatArrayRegion(a, 0, 6, v);
	m.gyro_x = v[0];
	m.gyro_y = v[1];
	m.gyro_z = v[2];
	m.accel_x = v[3];
	m.accel_y = v[4];
	m.accel_z = v[5];
	m.time_us = static_cast<uint64_t>(time_us);
	return true;
}

int16_t Axis(jint v) { return static_cast<int16_t>(std::max(-32768, std::min(32767, static_cast<int>(v)))); }

uint8_t Trigger(jint v) { return static_cast<uint8_t>(std::max(0, std::min(255, static_cast<int>(v)))); }

} // namespace

extern "C" {

#define FN(name) Java_net_gamernova_controltogether_GuestNative_##name

// ---- what comes to us

JNIEXPORT void JNICALL FN(setPictureAndSound)(JNIEnv *, jobject, jlong h, jboolean on)
{
	if(ct_session *s = S(h))
		ct_session_set_picture_and_sound(s, on ? 1 : 0);
}

JNIEXPORT void JNICALL FN(setVoice)(JNIEnv *, jobject, jlong h, jboolean on)
{
	if(ct_session *s = S(h))
		ct_session_set_voice(s, on ? 1 : 0);
}

JNIEXPORT void JNICALL FN(setVoicesHeard)(JNIEnv *, jobject, jlong h, jboolean on)
{
	if(ct_session *s = S(h))
		ct_session_set_voices_heard(s, on ? 1 : 0);
}

JNIEXPORT void JNICALL FN(setMusicOn)(JNIEnv *, jobject, jlong h, jboolean on)
{
	if(ct_session *s = S(h))
		ct_session_set_music_on(s, on ? 1 : 0);
}

JNIEXPORT void JNICALL FN(setMusicDuck)(JNIEnv *, jobject, jlong h, jboolean on)
{
	if(ct_session *s = S(h))
		ct_session_set_music_duck(s, on ? 1 : 0);
}

JNIEXPORT void JNICALL FN(mutePlayer)(JNIEnv *, jobject, jlong h, jint slot, jboolean muted)
{
	if(ct_session *s = S(h))
		ct_session_mute_player(s, slot, muted ? 1 : 0);
}

JNIEXPORT void JNICALL FN(setCams)(JNIEnv *, jobject, jlong h, jboolean on)
{
	if(ct_session *s = S(h))
		ct_session_set_cams(s, on ? 1 : 0);
}

JNIEXPORT void JNICALL FN(setNoStreams)(JNIEnv *, jobject, jlong h, jboolean on)
{
	if(ct_session *s = S(h))
		ct_session_set_no_streams(s, on ? 1 : 0);
}

// ---- dropped, and leaving

JNIEXPORT void JNICALL FN(setRejoin)(JNIEnv *, jobject, jlong h, jboolean on)
{
	if(ct_session *s = S(h))
		ct_session_set_rejoin(s, on ? 1 : 0);
}

JNIEXPORT jboolean JNICALL FN(rejoining)(JNIEnv *, jobject, jlong h)
{
	ct_session *s = S(h);
	return s && ct_session_rejoining(s) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL FN(setLeaveRest)(JNIEnv *, jobject, jlong h, jboolean on)
{
	if(ct_session *s = S(h))
		ct_session_set_leave_rest(s, on ? 1 : 0);
}

JNIEXPORT void JNICALL FN(requestKeyframe)(JNIEnv *, jobject, jlong h)
{
	if(ct_session *s = S(h))
		ct_session_request_keyframe(s);
}

// ---- the picture's numbers and the controller

JNIEXPORT void JNICALL FN(setShownStats)(JNIEnv *, jobject, jlong h, jdouble shown_fps, jdouble decode_ms, jlong dropped)
{
	if(ct_session *s = S(h))
		ct_session_set_shown_stats(s, shown_fps, decode_ms, static_cast<int64_t>(dropped));
}

JNIEXPORT void JNICALL FN(setControllerOff)(JNIEnv *, jobject, jlong h, jboolean off)
{
	if(ct_session *s = S(h))
		ct_session_set_controller_off(s, off ? 1 : 0);
}

JNIEXPORT void JNICALL FN(setTouches)(JNIEnv *env, jobject, jlong h, jintArray touches)
{
	ct_session *s = S(h);
	if(!s)
		return;
	ct_touch t[2];
	Touches(env, touches, t);
	ct_session_set_touches(s, t);
}

JNIEXPORT void JNICALL FN(setMotion)(JNIEnv *env, jobject, jlong h, jfloatArray motion, jlong time_us)
{
	ct_session *s = S(h);
	if(!s)
		return;
	ct_motion m{};
	ct_session_set_motion(s, Motion(env, motion, time_us, m) ? &m : nullptr);
}

/** One's own console or game computer (a ConsoleSession's handle). */
JNIEXPORT void JNICALL FN(ownTouches)(JNIEnv *env, jobject, jlong h, jintArray touches)
{
	ct_touch t[2];
	Touches(env, touches, t);
	if(ct_gc *g = ctjni::GcOf(h))
		ct_gc_set_touches(g, t);
	else if(ct_console *c = ctjni::ConsoleOf(h))
		ct_console_set_touches(c, t);
}

JNIEXPORT void JNICALL FN(ownMotion)(JNIEnv *env, jobject, jlong h, jfloatArray motion, jlong time_us)
{
	ct_motion m{};
	const ct_motion *p = Motion(env, motion, time_us, m) ? &m : nullptr;
	if(ct_gc *g = ctjni::GcOf(h))
		ct_gc_set_motion(g, p);
	else if(ct_console *c = ctjni::ConsoleOf(h))
		ct_console_set_motion(c, p);
}

// ---- the stream menu's buttons and the D-pad as the touchpad

JNIEXPORT jlong JNICALL FN(padfxNew)(JNIEnv *, jobject) { return reinterpret_cast<jlong>(ct_padfx_new()); }

JNIEXPORT void JNICALL FN(padfxFree)(JNIEnv *, jobject, jlong fx)
{
	if(fx)
		ct_padfx_free(Fx(fx));
}

JNIEXPORT void JNICALL FN(padfxMenuButtons)(JNIEnv *, jobject, jlong fx, jint buttons)
{
	if(fx)
		ct_padfx_set_menu_buttons(Fx(fx), static_cast<uint32_t>(buttons));
}

JNIEXPORT void JNICALL FN(padfxDpadTouch)(JNIEnv *, jobject, jlong fx, jint step, jint switch_buttons)
{
	if(fx)
		ct_padfx_set_dpad_touch(Fx(fx), step, static_cast<uint32_t>(switch_buttons));
}

/** [flags, buttons, l2, r2, lx, ly, rx, ry, the D-pad finger's id, x, y] */
JNIEXPORT jintArray JNICALL FN(padfxApply)(JNIEnv *env, jobject, jlong fx, jint buttons, jint l2, jint r2, jint lx, jint ly, jint rx,
	jint ry, jlong now_ms)
{
	ct_pad in{};
	in.buttons = static_cast<uint32_t>(buttons);
	in.l2 = Trigger(l2);
	in.r2 = Trigger(r2);
	in.left_x = Axis(lx);
	in.left_y = Axis(ly);
	in.right_x = Axis(rx);
	in.right_y = Axis(ry);
	ct_pad out = in;
	ct_touch touch{ -1, 0, 0 };
	const int flags = fx ? ct_padfx_apply(Fx(fx), &in, static_cast<uint64_t>(now_ms), &out, &touch) : 0;
	const jint v[11] = { flags, static_cast<jint>(out.buttons), out.l2, out.r2, out.left_x, out.left_y, out.right_x, out.right_y,
		touch.id, touch.x, touch.y };
	jintArray a = env->NewIntArray(11);
	env->SetIntArrayRegion(a, 0, 11, v);
	return a;
}

JNIEXPORT jint JNICALL FN(buttonFromIndex)(JNIEnv *, jobject, jint index) { return static_cast<jint>(ct_button_from_index(index)); }

// ---- sounds and the microphone

JNIEXPORT jstring JNICALL FN(soundFile)(JNIEnv *env, jobject, jint kind)
{
	const char *name = ct_sound_file(kind);
	return name ? env->NewStringUTF(name) : nullptr;
}

JNIEXPORT jintArray JNICALL FN(speakerSteps)(JNIEnv *env, jobject)
{
	int steps[4] = { 0, 0, 0, 0 };
	ct_sound_speaker_steps(steps);
	const jint v[4] = { steps[0], steps[1], steps[2], steps[3] };
	jintArray a = env->NewIntArray(4);
	env->SetIntArrayRegion(a, 0, 4, v);
	return a;
}

JNIEXPORT jint JNICALL FN(voiceLevel)(JNIEnv *env, jobject, jshortArray pcm, jint frames)
{
	if(!pcm || frames <= 0)
		return 0;
	const jsize n = std::min(env->GetArrayLength(pcm), frames);
	std::vector<int16_t> v(static_cast<size_t>(n));
	env->GetShortArrayRegion(pcm, 0, n, v.data());
	return ct_voice_level(v.data(), v.size());
}

JNIEXPORT jint JNICALL FN(voiceGate)(JNIEnv *, jobject) { return ct_voice_gate(); }

// ---- the keyboard and the mouse

JNIEXPORT void JNICALL FN(keypadUnbindAll)(JNIEnv *, jobject, jlong k)
{
	if(k)
		ct_keypad_unbind_all(K(k));
}

// ---- the host lets us run its viewer queue for our stream (ctroom.h ct_session_queue_*)

JNIEXPORT void JNICALL FN(queueOn)(JNIEnv *, jobject, jlong h, jboolean on)
{
	if(ct_session *s = S(h))
		ct_session_queue_on(s, on ? 1 : 0);
}

JNIEXPORT void JNICALL FN(queueSet)(JNIEnv *env, jobject, jlong h, jbyteArray json)
{
	if(ct_session *s = S(h))
		ct_session_queue_set(s, Text(env, json).c_str());
}

JNIEXPORT void JNICALL FN(queueRoundOver)(JNIEnv *, jobject, jlong h)
{
	if(ct_session *s = S(h))
		ct_session_queue_round_over(s);
}

JNIEXPORT void JNICALL FN(queueKeepRound)(JNIEnv *, jobject, jlong h)
{
	if(ct_session *s = S(h))
		ct_session_queue_keep_round(s);
}

JNIEXPORT void JNICALL FN(queueRemove)(JNIEnv *env, jobject, jlong h, jbyteArray entry)
{
	if(ct_session *s = S(h))
		ct_session_queue_remove(s, Text(env, entry).c_str());
}

JNIEXPORT void JNICALL FN(queueOwn)(JNIEnv *env, jobject, jlong h, jbyteArray entry, jint which, jboolean on)
{
	if(ct_session *s = S(h))
		ct_session_queue_own(s, Text(env, entry).c_str(), which, on ? 1 : 0);
}

JNIEXPORT void JNICALL FN(keypadBind)(JNIEnv *, jobject, jlong k, jint function, jint input)
{
	if(k)
		ct_keypad_bind(K(k), function, static_cast<uint32_t>(input));
}

JNIEXPORT void JNICALL FN(keypadOptions)(JNIEnv *env, jobject, jlong k, jboolean right_stick, jdouble sens_x, jdouble sens_y,
	jdoubleArray curve, jdouble dead_zone, jint smoothing_ms, jdouble aim_factor, jint aim_button, jboolean invert_y, jdouble walk)
{
	if(!k)
		return;
	double c[4] = { 0.2, 0.4, 0.6, 0.8 };
	if(curve && env->GetArrayLength(curve) >= 4)
		env->GetDoubleArrayRegion(curve, 0, 4, c);
	ct_keypad_options(K(k), right_stick ? 1 : 0, sens_x, sens_y, c, dead_zone, smoothing_ms, aim_factor, aim_button, invert_y ? 1 : 0, walk);
}

} // extern "C"
